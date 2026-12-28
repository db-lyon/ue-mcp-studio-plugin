// Copyright 2026 ue-mcp. All Rights Reserved.

#include "StudioPieCanvas.h"

#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"

namespace StudioPieCanvas
{
	static FVector2f Position(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		const FVector2f Local(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
		const FVector2f Extent(Geometry.GetLocalSize());
		return FVector2f(FMath::Clamp(Local.X / FMath::Max(Extent.X, 1.f), 0.f, 1.f),
			FMath::Clamp(Local.Y / FMath::Max(Extent.Y, 1.f), 0.f, 1.f));
	}

	static float Width(FVector2f Extent)
	{
		return FMath::Max(2.f, Extent.GetMin() / 240.f);
	}
}

void SStudioPieCanvas::Construct(const FArguments&)
{
	SetCursor(TOptional<EMouseCursor::Type>(EMouseCursor::Crosshairs));
	SetClipping(EWidgetClipping::ClipToBounds);
}

FReply SStudioPieCanvas::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton || bDrawing)
	{
		return FReply::Handled();
	}
	Marks.Add(FMark{Tool, Ink, {StudioPieCanvas::Position(Geometry, Event)}});
	bDrawing = true;
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SStudioPieCanvas::OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return OnMouseButtonDown(Geometry, Event);
}

void SStudioPieCanvas::Extend(const FGeometry& Geometry, const FPointerEvent& Event)
{
	FMark& Mark = Marks.Last();
	const FVector2f Point = StudioPieCanvas::Position(Geometry, Event);
	if (Point != Mark.Points.Last())
	{
		if (Mark.Tool == EStudioPieTool::Pen || Mark.Points.Num() == 1)
		{
			Mark.Points.Add(Point);
		}
		else
		{
			Mark.Points.Last() = Point;
		}
		Invalidate(EInvalidateWidgetReason::Paint);
	}
}

FReply SStudioPieCanvas::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (bDrawing)
	{
		Extend(Geometry, Event);
	}
	return FReply::Handled();
}

FReply SStudioPieCanvas::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (bDrawing && Event.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		Extend(Geometry, Event);
		bDrawing = false;
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Handled();
}

void SStudioPieCanvas::OnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	bDrawing = false;
	SLeafWidget::OnMouseCaptureLost(Event);
}

void SStudioPieCanvas::Undo()
{
	if (!bDrawing && HasMarks())
	{
		Marks.Pop();
		Invalidate(EInvalidateWidgetReason::Paint);
	}
}

// Build the same polyline for the Slate preview and the full-resolution screenshot.
TArray<FVector2f> SStudioPieCanvas::FMark::Path(FVector2f Extent) const
{
	const FVector2f A = Points[0] * Extent;
	const FVector2f B = Points.Last() * Extent;
	if (Points.Num() == 1 || (Tool != EStudioPieTool::Pen && A == B))
	{
		return {A, A + FVector2f(0.5f, 0)};
	}
	if (Tool == EStudioPieTool::Box)
	{
		return {A, FVector2f(B.X, A.Y), B, FVector2f(A.X, B.Y), A};
	}
	if (Tool == EStudioPieTool::Arrow)
	{
		const FVector2f Delta = B - A;
		const FVector2f Head = Delta.GetSafeNormal() * FMath::Min(Delta.Size() * 0.45f, StudioPieCanvas::Width(Extent) * 5.f);
		const FVector2f Wing = FVector2f(-Head.Y, Head.X) * 0.5f;
		return {A, B, B - Head + Wing, B, B - Head - Wing};
	}
	TArray<FVector2f> Result;
	if (Tool == EStudioPieTool::Circle)
	{
		const FVector2f Center = (A + B) * 0.5f;
		const FVector2f Radius = (B - A) * 0.5f;
		constexpr int32 Steps = 96;
		Result.Reserve(Steps + 1);
		for (int32 I = 0; I <= Steps; ++I)
		{
			const float Angle = UE_TWO_PI * I / Steps;
			Result.Add(Center + Radius * FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)));
		}
	}
	else
	{
		Result.Reserve(Points.Num());
		for (const FVector2f& Point : Points)
		{
			Result.Add(Point * Extent);
		}
	}
	return Result;
}

int32 SStudioPieCanvas::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const
{
	const FVector2f Extent(Geometry.GetLocalSize());
	for (const FMark& Mark : Marks)
	{
		FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Mark.Path(Extent),
			ESlateDrawEffect::None, FLinearColor::FromSRGBColor(Mark.Ink), true, StudioPieCanvas::Width(Extent));
	}
	return Layer;
}

void SStudioPieCanvas::DrawInto(TArray<FColor>& Pixels, FIntPoint Size) const
{
	if (Size.X <= 0 || Size.Y <= 0 || int64(Size.X) * Size.Y != Pixels.Num())
	{
		return;
	}
	const FVector2f Extent(Size.X, Size.Y);
	const float Radius = StudioPieCanvas::Width(Extent) * 0.5f;
	for (const FMark& Mark : Marks)
	{
		const TArray<FVector2f> Path = Mark.Path(Extent);
		for (int32 I = 1; I < Path.Num(); ++I)
		{
			// Overlapping round dabs keep long diagonals linear in length.
			const FVector2f Delta = Path[I] - Path[I - 1];
			const int32 Steps = FMath::Max(1, FMath::CeilToInt(Delta.Size() * 2.f / Radius));
			for (int32 J = 0; J <= Steps; ++J)
			{
				const FVector2f P = Path[I - 1] + Delta * (float(J) / Steps);
				const int32 Bottom = FMath::Min(Size.Y - 1, FMath::FloorToInt(P.Y + Radius));
				const int32 Right = FMath::Min(Size.X - 1, FMath::FloorToInt(P.X + Radius));
				for (int32 Y = FMath::Max(0, FMath::FloorToInt(P.Y - Radius)); Y <= Bottom; ++Y)
				{
					for (int32 X = FMath::Max(0, FMath::FloorToInt(P.X - Radius)); X <= Right; ++X)
					{
						if ((FVector2f(X + 0.5f, Y + 0.5f) - P).SizeSquared() <= Radius * Radius)
						{
							Pixels[Y * Size.X + X] = Mark.Ink;
						}
					}
				}
			}
		}
	}
}
