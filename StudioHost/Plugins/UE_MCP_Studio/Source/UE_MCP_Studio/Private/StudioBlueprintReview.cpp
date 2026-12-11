// Copyright 2026 ue-mcp. All Rights Reserved.

#include "StudioBlueprintReview.h"
#include "StudioDaemon.h"
#include "StudioDock.h"
#include "AssetRegistry/AssetData.h"
#include "ContentBrowserMenuContexts.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Engine/Blueprint.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "GraphEditor.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/PackageName.h"
#include "SMyBlueprint.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "UE_MCP_Studio"

DEFINE_LOG_CATEGORY_STATIC(LogStudioReview, Log, All);

namespace StudioBlueprintReview
{
	const FName DiffType(TEXT("SBlueprintDiff"));
	const FName GraphEditorType(TEXT("SGraphEditor"));
	const FName MyBlueprintType(TEXT("SMyBlueprint"));

	FTSTicker::FDelegateHandle Ticker;
	/** Windows already given the bar, so a window is wrapped once. */
	TArray<TWeakPtr<SWindow>> Decorated;

	void Notify(const FText& Text, bool bError)
	{
		FNotificationInfo Info(Text);
		Info.ExpireDuration = bError ? 8.f : 4.f;
		Info.bFireAndForget = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(bError ? SNotificationItem::CS_Fail : SNotificationItem::CS_Success);
		}
	}

	/** Send the review to Studio and open Studio on the session it starts. */
	void Send(const FString& OldPath, const FString& NewPath, const FString& Label)
	{
		FStudioDaemonInfo Info;
		if (!FStudioDaemon::ReadReady(Info))
		{
			Notify(LOCTEXT("ReviewNoDaemon", "Studio is not running. Open Studio once, then review again."), true);
			return;
		}
		TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
		Request->SetURL(FString::Printf(TEXT("http://127.0.0.1:%d/v1/ext/studio/review/blueprint"), Info.Port));
		Request->SetVerb(TEXT("POST"));
		Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Info.Token);
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentAsString(FStudioBlueprintReview::RequestBody(OldPath, NewPath, Label));
		Request->OnProcessRequestComplete().BindLambda([](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
		{
			const int32 Code = bOk && Response.IsValid() ? Response->GetResponseCode() : 0;
			if (Code == 201 || Code == 200)
			{
				FStudioDock::OpenStudio();
				return;
			}
			FText Message = FText::Format(LOCTEXT("ReviewFailed", "Studio did not start the review ({0})."), FText::AsNumber(Code));
			TSharedPtr<FJsonObject> Body;
			FString Error;
			if (Response.IsValid() && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Body) && Body.IsValid() && Body->TryGetStringField(TEXT("error"), Error))
			{
				Message = FText::FromString(Error);
			}
			UE_LOG(LogStudioReview, Warning, TEXT("review: %s"), *Message.ToString());
			Notify(Message, true);
		});
		Request->ProcessRequest();
	}

	void Collect(const TSharedRef<SWidget>& Widget, TArray<UBlueprint*>& Out, int32 Depth)
	{
		if (Depth > 200)
		{
			return;
		}
		UBlueprint* Found = nullptr;
		const FName Type = Widget->GetType();
		if (Type == GraphEditorType)
		{
			if (UEdGraph* Graph = StaticCastSharedRef<SGraphEditor>(Widget)->GetCurrentGraph())
			{
				Found = FBlueprintEditorUtils::FindBlueprintForGraph(Graph);
			}
		}
		else if (Type == MyBlueprintType)
		{
			Found = StaticCastSharedRef<SMyBlueprint>(Widget)->GetBlueprintObj();
		}
		if (Found)
		{
			Out.AddUnique(Found);
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 i = 0; Children && i < Children->Num(); ++i)
		{
			Collect(Children->GetChildAt(i), Out, Depth + 1);
		}
	}

	TSharedPtr<SWidget> FindDiff(const TSharedRef<SWidget>& Widget, int32 Depth)
	{
		if (Widget->GetType() == DiffType)
		{
			return Widget;
		}
		if (Depth > 6)
		{
			return nullptr;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 i = 0; Children && i < Children->Num(); ++i)
		{
			if (TSharedPtr<SWidget> Diff = FindDiff(Children->GetChildAt(i), Depth + 1))
			{
				return Diff;
			}
		}
		return nullptr;
	}

	/** Put the bar on top of a Blueprint Diff window; the diff itself is left as it was. */
	void Decorate(const TSharedRef<SWindow>& Window, const TSharedRef<SWidget>& Diff)
	{
		Decorated.Add(Window);
		const TSharedRef<SWidget> Content = Window->GetContent();
		const FString Title = Window->GetTitle().ToString();
		const TWeakPtr<SWidget> WeakDiff = Diff;
		Window->SetContent(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(FMargin(8.f, 4.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("ReviewHint", "Studio can review this change for logic errors, performance, naming and unused nodes."))
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.Text(LOCTEXT("ReviewWithStudio", "Review with Studio"))
						.ToolTipText(LOCTEXT("ReviewWithStudioTip", "Start a UE-MCP Studio session that reviews the difference between these two versions"))
						.OnClicked_Lambda([WeakDiff, Title]()
						{
							TSharedPtr<SWidget> D = WeakDiff.Pin();
							const TArray<UBlueprint*> Blueprints = D.IsValid() ? FStudioBlueprintReview::BlueprintsIn(D.ToSharedRef()) : TArray<UBlueprint*>();
							if (Blueprints.Num() == 0)
							{
								Notify(LOCTEXT("ReviewNoBlueprint", "This diff window names no Blueprint Studio can read."), true);
							}
							else
							{
								Send(Blueprints[0]->GetPathName(), Blueprints.Num() > 1 ? Blueprints[1]->GetPathName() : FString(), Title);
							}
							return FReply::Handled();
						})
					]
				]
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			[
				Content
			]);
	}

	void Visit(const TSharedRef<SWindow>& Window)
	{
		const bool bSeen = Decorated.ContainsByPredicate([&Window](const TWeakPtr<SWindow>& W) { return W.Pin() == Window; });
		if (!bSeen)
		{
			if (TSharedPtr<SWidget> Diff = FindDiff(Window->GetContent(), 0))
			{
				Decorate(Window, Diff.ToSharedRef());
			}
		}
		for (const TSharedRef<SWindow>& Child : Window->GetChildWindows())
		{
			Visit(Child);
		}
	}

	bool Tick(float)
	{
		if (!FSlateApplication::IsInitialized())
		{
			return true;
		}
		Decorated.RemoveAll([](const TWeakPtr<SWindow>& W) { return !W.IsValid(); });
		for (const TSharedRef<SWindow>& Window : FSlateApplication::Get().GetTopLevelWindows())
		{
			Visit(Window);
		}
		return true;
	}

	void ExtendAssetMenu()
	{
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AssetContextMenu");
		FToolMenuSection& Section = Menu->FindOrAddSection("CommonAssetActions");
		Section.AddDynamicEntry("UEMCPStudioReviewBlueprint", FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& InSection)
		{
			const UContentBrowserAssetContextMenuContext* Ctx = InSection.FindContext<UContentBrowserAssetContextMenuContext>();
			if (!Ctx || Ctx->SelectedAssets.Num() != 1)
			{
				return;
			}
			const FAssetData& Asset = Ctx->SelectedAssets[0];
			const UClass* Class = Asset.GetClass();
			if (!Class || !Class->IsChildOf(UBlueprint::StaticClass()))
			{
				return;
			}
			const FString Path = Asset.GetObjectPathString();
			const FString Name = Asset.AssetName.ToString();
			InSection.AddMenuEntry(
				"UEMCPStudioReviewBlueprintEntry",
				LOCTEXT("ReviewChanges", "Review changes with Studio"),
				LOCTEXT("ReviewChangesTip", "Start a UE-MCP Studio session that reviews this Blueprint against its source control head"),
				FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([Path, Name] { Send(Path, FString(), Name); })));
		}));
	}
}

FString FStudioBlueprintReview::RequestBody(const FString& OldPath, const FString& NewPath, const FString& Label)
{
	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("assetPath"), OldPath);
	if (NewPath.IsEmpty())
	{
		Body->SetStringField(TEXT("against"), TEXT("head"));
	}
	else
	{
		Body->SetStringField(TEXT("otherPath"), NewPath);
	}
	if (!Label.IsEmpty())
	{
		Body->SetStringField(TEXT("label"), Label);
	}
	FString Out;
	FJsonSerializer::Serialize(Body, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out));
	return Out;
}

TArray<UBlueprint*> FStudioBlueprintReview::BlueprintsIn(const TSharedRef<SWidget>& DiffWidget)
{
	TArray<UBlueprint*> Found;
	StudioBlueprintReview::Collect(DiffWidget, Found, 0);
	if (Found.Num() > 2)
	{
		Found.SetNum(2);
	}
	if (Found.Num() == 2 && !FPackageName::IsTempPackage(Found[0]->GetPackage()->GetName()) && FPackageName::IsTempPackage(Found[1]->GetPackage()->GetName()))
	{
		Found.Swap(0, 1);
	}
	return Found;
}

void FStudioBlueprintReview::Startup()
{
	using namespace StudioBlueprintReview;
	// The Blueprint Diff window has no toolbar extension point, so new diff windows are found as they open.
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), 0.5f);
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateLambda([]
	{
		FToolMenuOwnerScoped Owner(TEXT("UEMCPStudioBlueprintReview"));
		ExtendAssetMenu();
	}));
}

void FStudioBlueprintReview::Shutdown()
{
	using namespace StudioBlueprintReview;
	if (Ticker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
		Ticker.Reset();
	}
	Decorated.Reset();
	if (UToolMenus::TryGet())
	{
		UToolMenus::UnregisterOwner(TEXT("UEMCPStudioBlueprintReview"));
	}
}

#undef LOCTEXT_NAMESPACE
