// Copyright 2026 ue-mcp. All Rights Reserved.

#include "StudioPieCanvas.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStudioPieCanvasTest, "UE.Studio.Pie.Canvas",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStudioPieCanvasTest::RunTest(const FString&)
{
	const TSharedRef<SStudioPieCanvas> Canvas = SNew(SStudioPieCanvas);
	const FGeometry Geometry = FGeometry::MakeRoot(FVector2f(100, 100), FSlateLayoutTransform());
	const TSet<FKey> Buttons{EKeys::LeftMouseButton};
	auto Mouse = [&](float X, float Y)
	{
		const FVector2f P(X, Y);
		return FPointerEvent(0, P, P, Buttons, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	};
	TArray<FColor> Pixels;
	auto Render = [&]
	{
		Pixels.Init(FColor::Black, 200 * 200);
		Canvas->DrawInto(Pixels, FIntPoint(200, 200));
	};
	auto At = [&](int32 X, int32 Y) { return Pixels[Y * 200 + X]; };

	TestFalse(TEXT("Starts empty"), Canvas->HasMarks());
	Canvas->OnMouseButtonDown(Geometry, Mouse(0, 0));
	Canvas->OnMouseMove(Geometry, Mouse(50, 25));
	Canvas->OnMouseButtonUp(Geometry, Mouse(110, 110));
	Canvas->SetColor(FColor::Green);
	Canvas->SetTool(EStudioPieTool::Box);
	Canvas->OnMouseButtonDown(Geometry, Mouse(80, 80));
	Canvas->OnMouseButtonUp(Geometry, Mouse(20, 20));
	Render();
	TestEqual(TEXT("Pen follows intermediate samples at image resolution"), At(100, 50), FColor::Red);
	TestEqual(TEXT("Drag beyond the image clips to its edge"), At(199, 199), FColor::Red);
	TestEqual(TEXT("Backwards box has a left edge"), At(40, 100), FColor::Green);
	TestEqual(TEXT("Box leaves the center untouched"), At(100, 100), FColor::Black);

	Canvas->Undo();
	Canvas->SetTool(EStudioPieTool::Circle);
	Canvas->OnMouseButtonDown(Geometry, Mouse(20, 20));
	Canvas->OnMouseButtonUp(Geometry, Mouse(80, 80));
	Render();
	TestEqual(TEXT("Circle touches the top midpoint"), At(100, 40), FColor::Green);
	TestEqual(TEXT("Undo removed the box corner"), At(40, 40), FColor::Black);

	Canvas->SetColor(FColor::White);
	Canvas->SetTool(EStudioPieTool::Arrow);
	Canvas->OnMouseButtonDown(Geometry, Mouse(20, 50));
	Canvas->OnMouseButtonUp(Geometry, Mouse(80, 50));
	Render();
	TestEqual(TEXT("Arrow shaft"), At(100, 100), FColor::White);
	TestEqual(TEXT("Arrowhead"), At(150, 105), FColor::White);
	TestEqual(TEXT("Newer stroke covers older stroke"), At(160, 100), FColor::White);
	Canvas->Undo();
	Canvas->Undo();
	Canvas->Undo();
	TestFalse(TEXT("All strokes undone"), Canvas->HasMarks());
	return true;
}

#endif
