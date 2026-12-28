// Copyright 2026 ue-mcp. All Rights Reserved.

#include "StudioPie.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageUtils.h"
#include "Kismet2/DebuggerCommands.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Widgets/SViewport.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStudioPiePauseTest, "UE.Studio.PIE.Pause",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FStudioPiePauseTest::RunTest(const FString&)
{
	if (!TestFalse(TEXT("Starts outside PIE"), GEditor->PlayWorld != nullptr)) return false;
	TestFalse(TEXT("Outside PIE falls through to Ask Studio"), StudioPie::Open());
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]()
	{
		const FModifierKeysState CtrlAlt(false, false, true, false, true, false, false, false, false);
		TestTrue(TEXT("PIE handles Ctrl+Alt+Space"), FSlateApplication::Get().ProcessKeyDownEvent(
			FKeyEvent(EKeys::SpaceBar, CtrlAlt, 0, false, 0, 0)));
		TestTrue(TEXT("Paused immediately"), GEditor->PlayWorld && GEditor->PlayWorld->bDebugPauseExecution);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]()
	{
		UWorld* World = GEditor->PlayWorld;
		if (!World) return true;
		TestTrue(TEXT("Still paused"), World->bDebugPauseExecution);
		if (FParse::Param(FCommandLine::Get(), TEXT("StudioPiePreview")) && World->GetGameViewport())
		{
			const auto Widget = World->GetGameViewport()->GetGameViewportWidget();
			FIntVector Size(0);
			TArray<FColor> Frame;
			if (Widget && FSlateApplication::Get().TakeScreenshot(Widget.ToSharedRef(), Frame, Size))
			{
				for (FColor& Pixel : Frame) Pixel.A = 255;
				TArray64<uint8> Png;
				FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Frame, Png);
				FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("StudioPiePreview.png")));
			}
		}
		TestTrue(TEXT("Cancel closes the overlay"), StudioPie::Cancel());
		TestFalse(TEXT("Cancel resumes play"), World->bDebugPauseExecution);
		FPlayWorldCommandCallbacks::PausePlaySession_Clicked();
		StudioPie::Open();
		TestTrue(TEXT("Can annotate while paused"), StudioPie::Cancel());
		TestTrue(TEXT("Manual pause survives cancel"), World->bDebugPauseExecution);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
