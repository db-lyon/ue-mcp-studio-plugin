// Copyright 2026 ue-mcp. All Rights Reserved.

#include "StudioPieSend.h"

#include "StudioDaemon.h"
#include "Dom/JsonObject.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/AutomationTest.h"
#include "Misc/Base64.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"

namespace StudioPieSend
{
	using FBody = TSharedPtr<FJsonObject>;
	using FHttpResult = TFunction<void(int32, FBody)>;

	static void Request(const FStudioDaemonInfo& Info, const FString& Path, FBody Body, FHttpResult Reply)
	{
		auto Http = FHttpModule::Get().CreateRequest();
		Http->SetURL(FString::Printf(TEXT("http://127.0.0.1:%d/v1/ext/studio/sessions%s"), Info.Port, *Path));
		Http->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Info.Token);
		Http->SetVerb(Body ? TEXT("POST") : TEXT("GET"));
		Http->SetTimeout(30.f);
		if (Body)
		{
			FString Json;
			FJsonSerializer::Serialize(Body.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
			Http->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
			Http->SetContentAsString(Json);
		}
		Http->OnProcessRequestComplete().BindLambda([Reply = MoveTemp(Reply)](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			FBody Result;
			const int32 Code = bOk && Response ? Response->GetResponseCode() : 0;
			if (Code && !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Result))
			{
				Result.Reset();
			}
			Reply(Code, Result);
		});
		Http->ProcessRequest();
	}

	static FString Failure(int32 Code, const FBody& Result)
	{
		FString Detail;
		if (Result && Result->TryGetStringField(TEXT("error"), Detail) && !Detail.IsEmpty())
		{
			return Detail;
		}
		return Code ? FString::Printf(TEXT("Studio returned HTTP %d."), Code)
			: TEXT("Cannot reach Studio. Open Studio and try again.");
	}

	// GET /sessions already orders by updatedAt, newest first.
	static TArray<FStudioPieSession> ActiveSessions(const TArray<TSharedPtr<FJsonValue>>& Rows)
	{
		TArray<FStudioPieSession> Sessions;
		for (const auto& Row : Rows)
		{
			const FBody* Item = nullptr;
			bool bArchived = false;
			FStudioPieSession Session;
			if (!Row || !Row->TryGetObject(Item) || !Item || !Item->IsValid()
				|| ((*Item)->TryGetBoolField(TEXT("archived"), bArchived) && bArchived)
				|| !(*Item)->TryGetStringField(TEXT("id"), Session.Id) || Session.Id.IsEmpty())
			{
				continue;
			}
			(*Item)->TryGetStringField(TEXT("title"), Session.Title);
			if (Session.Title.IsEmpty() || Session.Title == TEXT("New session"))
			{
				Session.Title = TEXT("Untitled (") + Session.Id.Left(8) + TEXT(")");
			}
			Sessions.Add(MoveTemp(Session));
		}
		return Sessions;
	}

	void List(TFunction<void(TArray<FStudioPieSession>, FString)> Done)
	{
		FStudioDaemonInfo Info;
		if (!FStudioDaemon::ReadReady(Info))
		{
			Done({}, Failure(0, nullptr));
			return;
		}
		Request(Info, FString(), nullptr, [Done = MoveTemp(Done)](int32 Code, FBody Result)
		{
			const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
			if (Code == 200 && Result && Result->TryGetArrayField(TEXT("sessions"), Rows))
			{
				Done(ActiveSessions(*Rows), FString());
				return;
			}
			Done({}, Failure(Code, Result));
		});
	}

	// One request at a time. Each completion holds the submission until the next request takes over.
	struct FSubmission : TSharedFromThis<FSubmission>
	{
		TFunction<void(const FString&, FBody, FHttpResult)> Post;
		TFunction<void(FString)> Done;
		FString Id;
		FString Text;
		TArray64<uint8> Png;
		FString UploadId = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		static constexpr int64 PartBytes = 4 * 1024 * 1024; // shared ATTACHMENT_PART_BYTES

		void Start()
		{
			if (!Id.IsEmpty())
			{
				Upload(0);
				return;
			}
			Post(FString(), MakeShared<FJsonObject>(), [Self = AsShared()](int32 Code, FBody Result)
			{
				if (Code != 201 || !Result || !Result->TryGetStringField(TEXT("id"), Self->Id) || Self->Id.IsEmpty())
				{
					Self->Done(Failure(Code, Result));
					return;
				}
				Self->Upload(0);
			});
		}

		void Upload(int64 Offset)
		{
			const int64 Count = FMath::Min(PartBytes, Png.Num() - Offset);
			const int64 Next = Offset + Count;
			const bool bLast = Next == Png.Num();
			auto Body = MakeShared<FJsonObject>();
			Body->SetStringField(TEXT("name"), TEXT("PIE.png"));
			Body->SetStringField(TEXT("type"), TEXT("image/png"));
			Body->SetStringField(TEXT("data"), FBase64::Encode(Png.GetData() + Offset, static_cast<uint32>(Count)));
			if (Png.Num() > PartBytes)
			{
				auto Part = MakeShared<FJsonObject>();
				Part->SetStringField(TEXT("id"), UploadId);
				Part->SetNumberField(TEXT("index"), Offset / PartBytes);
				Part->SetBoolField(TEXT("last"), bLast);
				Body->SetObjectField(TEXT("part"), Part);
			}
			Post(TEXT("/") + Id + TEXT("/attachments"), Body, [Self = AsShared(), Next, bLast](int32 Code, FBody Result)
			{
				FString Attachment;
				if (!bLast && Code == 202)
				{
					Self->Upload(Next);
				}
				else if (bLast && Code == 201 && Result && Result->TryGetStringField(TEXT("id"), Attachment) && !Attachment.IsEmpty())
				{
					Self->Message(Attachment);
				}
				else
				{
					Self->Done(Failure(Code, Result));
				}
			});
		}

		void Message(const FString& Attachment)
		{
			// Without "now", Studio queues the message behind a busy turn.
			auto Body = MakeShared<FJsonObject>();
			Body->SetStringField(TEXT("text"), Text);
			Body->SetArrayField(TEXT("attachments"), { MakeShared<FJsonValueString>(Attachment) });
			Post(TEXT("/") + Id + TEXT("/messages"), Body, [Self = AsShared()](int32 Code, FBody Result)
			{
				FString Session;
				if (Code == 202 && Result && Result->TryGetStringField(TEXT("sessionId"), Session) && Session == Self->Id)
				{
					Self->Done(FString());
					return;
				}
				Self->Done(Code ? Failure(Code, Result) : TEXT("Check the session before retrying. Studio did not confirm delivery."));
			});
		}
	};

	void Send(FString SessionId, FString Text, TArray64<uint8> Png, TFunction<void(FString)> Done)
	{
		FStudioDaemonInfo Info;
		if (!FStudioDaemon::ReadReady(Info))
		{
			Done(Failure(0, nullptr));
			return;
		}
		if (Png.IsEmpty())
		{
			Done(TEXT("The screenshot is empty."));
			return;
		}
		auto Submission = MakeShared<FSubmission>();
		Submission->Post = [Info](const FString& Path, FBody Body, FHttpResult Reply) { Request(Info, Path, Body, MoveTemp(Reply)); };
		Submission->Id = MoveTemp(SessionId);
		Submission->Text = MoveTemp(Text);
		Submission->Png = MoveTemp(Png);
		Submission->Done = MoveTemp(Done);
		Submission->Start();
	}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStudioPieSendTest, "UE.Studio.PIE.Send",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStudioPieSendTest::RunTest(const FString&)
{
	using namespace StudioPieSend;
	FBody ListBody;
	const FString Json = TEXT(R"({"sessions":[{"id":"a","archived":true},{"id":"b","title":"Latest"},{"id":"c","title":"Older"}]})");
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), ListBody))
	{
		return false;
	}
	auto Sessions = ActiveSessions(ListBody->GetArrayField(TEXT("sessions")));
	TestEqual(TEXT("skip archived"), Sessions.Num(), 2);
	TestTrue(TEXT("most recent first"), Sessions.Num() && Sessions[0].Id == TEXT("b"));

	for (bool bNew : { true, false })
	{
		auto Submission = MakeShared<FSubmission>();
		if (!bNew)
		{
			Submission->Id = TEXT("b");
		}
		Submission->Text = TEXT("Test feedback");
		Submission->Png.AddZeroed(bNew ? FSubmission::PartBytes + 2 : 2);
		int32 Calls = 0;
		int32 Completions = 0;
		Submission->Post = [&](const FString& Path, FBody Body, FHttpResult Reply)
		{
			++Calls;
			auto Result = MakeShared<FJsonObject>();
			if (Path.IsEmpty())
			{
				TestTrue(TEXT("only create when requested"), bNew);
				Result->SetStringField(TEXT("id"), TEXT("b"));
				Reply(201, Result);
			}
			else if (Path == TEXT("/b/attachments"))
			{
				TestEqual(TEXT("image type"), Body->GetStringField(TEXT("type")), FString(TEXT("image/png")));
				if (bNew && Calls == 2)
				{
					TestFalse(TEXT("first chunk"), Body->GetObjectField(TEXT("part"))->GetBoolField(TEXT("last")));
					Reply(202, Result);
					return;
				}
				TestEqual(TEXT("last bytes"), Body->GetStringField(TEXT("data")), FString(TEXT("AAA=")));
				Result->SetStringField(TEXT("id"), TEXT("image"));
				Reply(201, Result);
			}
			else
			{
				TestEqual(TEXT("recipient"), Path, FString(TEXT("/b/messages")));
				TestEqual(TEXT("text"), Body->GetStringField(TEXT("text")), Submission->Text);
				TestEqual(TEXT("attachment"), Body->GetArrayField(TEXT("attachments"))[0]->AsString(), FString(TEXT("image")));
				TestFalse(TEXT("leave running turns alone"), Body->HasField(TEXT("now")));
				Result->SetStringField(TEXT("sessionId"), TEXT("b"));
				Result->SetStringField(TEXT("to"), TEXT("queue"));
				Reply(202, Result);
			}
		};
		Submission->Done = [&](FString Error)
		{
			++Completions;
			TestTrue(TEXT("accepted"), Error.IsEmpty());
		};
		Submission->Start();
		TestEqual(TEXT("requests"), Calls, bNew ? 4 : 2);
		TestEqual(TEXT("complete once"), Completions, 1);
	}
	return true;
}
#endif
