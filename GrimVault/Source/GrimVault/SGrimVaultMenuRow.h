// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

DECLARE_DELEGATE_OneParam(FOnGrimVaultMenuStep, int32 /*Direction: -1 or 1*/);
DECLARE_DELEGATE_RetVal_TwoParams(TSharedPtr<SWidget>, FOnGrimVaultMenuNeighbour, const SWidget* /*From*/, int32 /*Direction*/);

/**
 * One focusable line of the pause menu, the same for mouse, keyboard and gamepad: a button (OnActivate),
 * a value with arrows (OnStep, changed with left / right) or a read-only line. A / Enter activates a button
 * and steps a value forwards. Up / down ask the owner for the neighbouring row.
 */
class SGrimVaultMenuRow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGrimVaultMenuRow) {}
		SLATE_ARGUMENT(FText, Label)
		/** Shown on the right; between arrows when OnStep is bound. */
		SLATE_ATTRIBUTE(FText, Value)
		/** A third column (the gamepad binding on the controls page). */
		SLATE_ARGUMENT(FText, SecondValue)
		/** 0..1: draws a bar under the value (volumes). */
		SLATE_ARGUMENT(TFunction<float()>, Fraction)
		SLATE_EVENT(FOnGrimVaultMenuStep, OnStep)
		SLATE_EVENT(FSimpleDelegate, OnActivate)
		SLATE_EVENT(FOnGrimVaultMenuNeighbour, OnNeighbour)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return IsEnabled(); }
	virtual FNavigationReply OnNavigation(const FGeometry& MyGeometry, const FNavigationEvent& InNavigationEvent) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	void Activate();
	TSharedRef<SWidget> MakeArrow(const TCHAR* Glyph, int32 Direction);

	FOnGrimVaultMenuStep OnStep;
	FSimpleDelegate OnActivate;
	FOnGrimVaultMenuNeighbour OnNeighbour;
};
