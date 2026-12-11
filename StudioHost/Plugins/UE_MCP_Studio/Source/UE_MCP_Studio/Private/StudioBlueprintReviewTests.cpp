// Copyright 2026 ue-mcp. All Rights Reserved.

#include "StudioBlueprintReview.h"
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/SNullWidget.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStudioReviewBodyTest, "UE.Studio.BlueprintReview.RequestBody",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStudioReviewBodyTest::RunTest(const FString&)
{
	auto Parse = [](const FString& Text)
	{
		TSharedPtr<FJsonObject> Out;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Out);
		return Out;
	};
	const TSharedPtr<FJsonObject> Two = Parse(FStudioBlueprintReview::RequestBody(TEXT("/Temp/Game/BP_Door-1.BP_Door"), TEXT("/Game/BP_Door.BP_Door"), TEXT("BP_Door - Blueprint Diff")));
	if (!TestTrue(TEXT("two versions parse"), Two.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("the older version is assetPath"), Two->GetStringField(TEXT("assetPath")), FString(TEXT("/Temp/Game/BP_Door-1.BP_Door")));
	TestEqual(TEXT("the newer version is otherPath"), Two->GetStringField(TEXT("otherPath")), FString(TEXT("/Game/BP_Door.BP_Door")));
	TestFalse(TEXT("no against with two versions"), Two->HasField(TEXT("against")));
	TestEqual(TEXT("the window title is the label"), Two->GetStringField(TEXT("label")), FString(TEXT("BP_Door - Blueprint Diff")));

	const TSharedPtr<FJsonObject> One = Parse(FStudioBlueprintReview::RequestBody(TEXT("/Game/BP_Door.BP_Door"), FString(), FString()));
	if (!TestTrue(TEXT("one version parses"), One.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("one Blueprint is diffed against the source control head"), One->GetStringField(TEXT("against")), FString(TEXT("head")));
	TestFalse(TEXT("no label when none is given"), One->HasField(TEXT("label")));
	TestEqual(TEXT("a widget with no diff panels names no Blueprint"), FStudioBlueprintReview::BlueprintsIn(SNullWidget::NullWidget).Num(), 0);
	return true;
}

#endif
