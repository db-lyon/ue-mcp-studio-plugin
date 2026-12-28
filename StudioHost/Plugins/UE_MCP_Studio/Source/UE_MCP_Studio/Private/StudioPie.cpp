// Copyright 2026 ue-mcp. All Rights Reserved.

#include "StudioPie.h"
#include "StudioPieCanvas.h"
#include "StudioPieSend.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "ImageUtils.h"
#include "Kismet2/DebuggerCommands.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Images/SImage.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "StudioPie"

namespace StudioPie
{
	class SAnnotation;
	static TSharedPtr<SAnnotation> Active;
	static TWeakObjectPtr<UGameViewportClient> Client;
	static FDelegateHandle EndHandle;
	static FDelegateHandle ResumeHandle;
	static bool bResume = false;
	static void Close(bool bRestore);

	using FOption = TSharedPtr<FStudioPieSession>;
	class SAnnotation : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SAnnotation) {}
		SLATE_END_ARGS()

		bool bSending = false;

		void Construct(const FArguments&, UTexture2D* Image, TArray<FColor> Frame, FString Context)
		{
			Texture.Reset(Image);
			Pixels = MoveTemp(Frame);
			Details = MoveTemp(Context);
			Size = FIntPoint(Image->GetSizeX(), Image->GetSizeY());
			Brush.SetResourceObject(Image);
			Brush.ImageSize = FVector2f(Size.X, Size.Y);
			Brush.DrawAs = ESlateBrushDrawType::Image;
			Canvas = SNew(SStudioPieCanvas);
			SetCursor(TOptional<EMouseCursor::Type>(EMouseCursor::Default));

			TSharedRef<SWrapBox> Tools = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4, 3));
			auto AddTool = [&](EStudioPieTool Mode, FText Label)
			{
				Tools->AddSlot()
				[
					SNew(SButton).Text(Label).ContentPadding(FMargin(9, 5))
					.ButtonColorAndOpacity_Lambda([this, Mode] { return Tool == Mode ? FLinearColor(0.1f, 0.48f, 1.f) : FLinearColor::White; })
					.OnClicked_Lambda([this, Mode] { Canvas->SetTool(Tool = Mode); return FReply::Handled(); })
				];
			};
			AddTool(EStudioPieTool::Pen, LOCTEXT("Pen", "Pen"));
			AddTool(EStudioPieTool::Box, LOCTEXT("Box", "Box"));
			AddTool(EStudioPieTool::Circle, LOCTEXT("Circle", "Circle"));
			AddTool(EStudioPieTool::Arrow, LOCTEXT("Arrow", "Arrow"));
			for (FColor Swatch : { FColor::Red, FColor::Yellow, FColor::Green, FColor::Cyan, FColor::Magenta, FColor::White, FColor::Black })
			{
				Tools->AddSlot()
				[
					SNew(SButton).ContentPadding(4)
					.ButtonColorAndOpacity_Lambda([this, Swatch] { return Ink == Swatch ? FLinearColor(0.1f, 0.48f, 1.f) : FLinearColor::White; })
					.OnClicked_Lambda([this, Swatch] { Canvas->SetColor(Ink = Swatch); return FReply::Handled(); })
					[ SNew(SColorBlock).Color(FLinearColor::FromSRGBColor(Swatch)).Size(FVector2D(18, 18)) ]
				];
			}
			Tools->AddSlot()
			[
				SNew(SButton).Text(LOCTEXT("Undo", "Undo")).ContentPadding(FMargin(9, 5))
				.IsEnabled_Lambda([this] { return Canvas->HasMarks(); })
				.OnClicked_Lambda([this] { Canvas->Undo(); return FReply::Handled(); })
			];

			ChildSlot
			[
				SNew(SBorder).BorderImage(FAppStyle::GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.015f, 0.015f, 0.02f))
				.Padding(8).IsEnabled_Lambda([this] { return !bSending; })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ Tools ]
					+ SVerticalBox::Slot().FillHeight(1).Padding(0, 6)
					[
						SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()[ SNew(SImage).Image(&Brush) ]
							+ SOverlay::Slot()[ Canvas.ToSharedRef() ]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(58)
						[
							SAssignNew(Comment, SMultiLineEditableTextBox).AutoWrapText(true)
							.HintText(LOCTEXT("Comment", "What did you notice?"))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
						[ SNew(STextBlock).Text(LOCTEXT("Session", "Session")) ]
						+ SHorizontalBox::Slot().FillWidth(1)
						[
							SAssignNew(Selector, SComboBox<FOption>).OptionsSource(&Options)
							.OnGenerateWidget_Lambda([](FOption Item) { return SNew(STextBlock).Text(FText::FromString(Item->Title)); })
							.OnSelectionChanged_Lambda([this](FOption Item, ESelectInfo::Type) { Selected = Item; })
							[
								SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
								.Text_Lambda([this]
								{
									if (Selected) return FText::FromString(Selected->Title);
									return Error.IsEmpty() ? LOCTEXT("Loading", "Loading sessions") : LOCTEXT("Offline", "Sessions unavailable");
								})
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
						[
							SNew(SButton).Text(LOCTEXT("Reload", "Retry"))
							.Visibility_Lambda([this] { return !Selected && !Error.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
							.OnClicked_Lambda([this] { Load(); return FReply::Handled(); })
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
						[
							SNew(SButton).Text(LOCTEXT("Cancel", "Cancel")).ContentPadding(FMargin(12, 5))
							.OnClicked_Lambda([] { Cancel(); return FReply::Handled(); })
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton).ButtonStyle(FAppStyle::Get(), "PrimaryButton").ContentPadding(FMargin(12, 5))
							.Text_Lambda([this] { return bSending ? LOCTEXT("Sending", "Sending") : LOCTEXT("Submit", "Submit"); })
							.IsEnabled_Lambda([this] { return Selected && (Canvas->HasMarks() || !Comment->GetText().IsEmptyOrWhitespace()); })
							.OnClicked(this, &SAnnotation::Submit)
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FLinearColor(1.f, .55f, .25f))
						.Visibility_Lambda([this] { return Error.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
						.Text_Lambda([this] { return FText::FromString(Error); })
					]
				]
			];
		}

		virtual bool SupportsKeyboardFocus() const override { return true; }

		bool DismissMenu()
		{
			if (!Selector->IsOpen()) return false;
			Selector->SetIsOpen(false);
			return true;
		}

		void Load()
		{
			Error.Reset();
			StudioPieSend::List([Weak = TWeakPtr<SAnnotation>(SharedThis(this))](TArray<FStudioPieSession> Items, FString Problem)
			{
				auto Self = Weak.Pin();
				if (!Self || Self != Active) return;
				Self->Error = MoveTemp(Problem);
				if (!Self->Error.IsEmpty()) return;
				Items.Add(FStudioPieSession{ FString(), LOCTEXT("New", "New session").ToString() });
				for (auto& Item : Items) Self->Options.Add(MakeShared<FStudioPieSession>(MoveTemp(Item)));
				Self->Selector->RefreshOptions();
				Self->Selector->SetSelectedItem(Self->Options[0]);
			});
		}

	private:
		FReply Submit()
		{
			if (bSending || !Selected) return FReply::Handled();
			TArray<FColor> Output = Pixels;
			Canvas->DrawInto(Output, Size);
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Output, Png);
			if (Png.IsEmpty())
			{
				Error = LOCTEXT("Encode", "Could not save the screenshot.").ToString();
				return FReply::Handled();
			}
			FString Text = Details;
			const FString Note = Comment->GetText().ToString().TrimStartAndEnd();
			if (!Note.IsEmpty()) Text += TEXT("\n\nComment\n") + Note;
			bSending = true;
			Error.Reset();
			StudioPieSend::Send(Selected->Id, MoveTemp(Text), MoveTemp(Png), [Weak = TWeakPtr<SAnnotation>(SharedThis(this))](FString Problem)
			{
				auto Self = Weak.Pin();
				if (!Self || Self != Active) return;
				Self->bSending = false;
				if (Problem.IsEmpty()) Close(true);
				else Self->Error = MoveTemp(Problem);
			});
			return FReply::Handled();
		}

		TStrongObjectPtr<UTexture2D> Texture;
		FSlateBrush Brush;
		FIntPoint Size;
		TArray<FColor> Pixels;
		FString Details, Error;
		EStudioPieTool Tool = EStudioPieTool::Pen;
		FColor Ink = FColor::Red;
		TSharedPtr<SStudioPieCanvas> Canvas;
		TSharedPtr<SMultiLineEditableTextBox> Comment;
		TArray<FOption> Options;
		TSharedPtr<SComboBox<FOption>> Selector;
		FOption Selected;
	};

	static void Close(bool bRestore)
	{
		FEditorDelegates::EndPIE.Remove(EndHandle);
		FEditorDelegates::ResumePIE.Remove(ResumeHandle);
		if (Client.IsValid() && Active)
		{
			Client->RemoveViewportWidgetContent(Active.ToSharedRef());
		}
		Active.Reset();
		Client.Reset();
		const bool bShouldResume = bResume && bRestore;
		bResume = false;
		if (bShouldResume && GEditor && GEditor->PlayWorld && GEditor->PlayWorld->bDebugPauseExecution)
		{
			FPlayWorldCommandCallbacks::ResumePlaySession_Clicked();
		}
	}

	bool Cancel()
	{
		if (!Active) return false;
		if (!Active->bSending && !Active->DismissMenu()) Close(true);
		return true;
	}

	void Shutdown()
	{
		if (Active) Close(true);
	}

	bool Open()
	{
		if (Active) return true;
		if (!GEditor || !GEditor->PlayWorld || !FPlayWorldCommandCallbacks::IsInPIE()) return false;

		auto& App = FSlateApplication::Get();
		UWorld* World = GEditor->PlayWorld;
		// In multiplayer PIE the focused client can differ from the first play world.
		for (const auto& Context : GEditor->GetWorldContexts())
		{
			if (Context.WorldType != EWorldType::PIE || !Context.GameViewport) continue;
			const auto Widget = Context.GameViewport->GetGameViewportWidget();
			if (Widget && (Widget->HasKeyboardFocus() || Widget->HasFocusedDescendants()))
			{
				World = Context.World();
				break;
			}
		}
		Client = World->GetGameViewport();
		const auto View = Client.IsValid() ? Client->GetGameViewportWidget() : nullptr;
		bResume = !World->bDebugPauseExecution;
		if (bResume) FPlayWorldCommandCallbacks::PausePlaySession_Clicked();

		// Capture Slate too, so the frame includes UMG. Never capture the annotation controls.
		TArray<FColor> Frame;
		FIntVector Dimensions(0);
		UTexture2D* Image = nullptr;
		if (World->bDebugPauseExecution && View && App.TakeScreenshot(View.ToSharedRef(), Frame, Dimensions)
			&& Frame.Num() == Dimensions.X * Dimensions.Y)
		{
			for (FColor& Pixel : Frame) Pixel.A = 255;
			Image = UTexture2D::CreateTransient(Dimensions.X, Dimensions.Y, PF_B8G8R8A8, NAME_None,
				TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Frame.GetData()), int64(Frame.Num()) * sizeof(FColor)));
		}
		if (!Image)
		{
			Close(true);
			FSlateNotificationManager::Get().AddNotification(FNotificationInfo(LOCTEXT("Capture", "Studio could not capture the PIE viewport.")));
			return true;
		}
		Image->UpdateResource();
		const FString Context = FString::Printf(TEXT("Play In Editor feedback\nMap: %s\nGame time: %.2f s\nScreenshot: PIE.png (%d × %d)"),
			*World->GetMapName(), World->GetTimeSeconds(), Dimensions.X, Dimensions.Y);
		Active = SNew(SAnnotation, Image, MoveTemp(Frame), Context);
		Client->AddViewportWidgetContent(Active.ToSharedRef(), MAX_int32 - 1);
		EndHandle = FEditorDelegates::EndPIE.AddLambda([](bool) { Close(false); });
		ResumeHandle = FEditorDelegates::ResumePIE.AddLambda([](bool) { Close(false); });
		App.ReleaseAllPointerCapture();
		App.SetKeyboardFocus(Active);
		Active->Load();
		return true;
	}
}

#undef LOCTEXT_NAMESPACE
