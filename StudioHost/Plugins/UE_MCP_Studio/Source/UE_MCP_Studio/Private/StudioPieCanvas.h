// Copyright 2026 ue-mcp. All Rights Reserved.

#pragma once

#include "Widgets/SLeafWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

enum class EStudioPieTool { Pen, Box, Circle, Arrow };

/** Transparent input surface. Its parent fits it to the captured frame. */
class SStudioPieCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SStudioPieCanvas) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	void SetTool(EStudioPieTool InTool) { Tool = InTool; }
	void SetColor(FColor InColor) { Ink = InColor; }
	void Undo();
	bool HasMarks() const { return !Marks.IsEmpty(); }
	void DrawInto(TArray<FColor>& Pixels, FIntPoint Size) const;

	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&) override;
	virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override;

private:
	struct FMark
	{
		EStudioPieTool Tool;
		FColor Ink;
		TArray<FVector2f> Points; // Fractions of the image width and height.
		TArray<FVector2f> Path(FVector2f Extent) const;
	};

	EStudioPieTool Tool = EStudioPieTool::Pen;
	FColor Ink = FColor::Red;
	TArray<FMark> Marks;
	bool bDrawing = false;

	void Extend(const FGeometry&, const FPointerEvent&);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
		int32, const FWidgetStyle&, bool) const override;
};
