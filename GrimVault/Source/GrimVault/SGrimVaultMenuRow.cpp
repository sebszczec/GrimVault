// Fill out your copyright notice in the Description page of Project Settings.

#include "SGrimVaultMenuRow.h"

#include "Framework/Application/SlateApplication.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor RowColor(0.10f, 0.10f, 0.13f, 0.85f);
	const FLinearColor FocusedRowColor(0.22f, 0.14f, 0.025f, 1.0f);
	constexpr float ValueWidth = 190.0f;
}

void SGrimVaultMenuRow::Construct(const FArguments& InArgs)
{
	OnStep = InArgs._OnStep;
	OnActivate = InArgs._OnActivate;
	OnNeighbour = InArgs._OnNeighbour;

	const bool bStepper = OnStep.IsBound();
	const bool bHasValue = InArgs._Value.IsBound() || !InArgs._Value.Get(FText::GetEmpty()).IsEmpty();
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 13);

	const auto RowTextColor = [this]()
	{
		return FSlateColor(HasKeyboardFocus() ? FLinearColor::White : FLinearColor(0.72f, 0.72f, 0.72f));
	};

	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		.HAlign(bHasValue ? HAlign_Left : HAlign_Center)
		[
			SNew(STextBlock).Text(InArgs._Label).Font(Font).ColorAndOpacity_Lambda(RowTextColor)
		];

	if (bStepper)
	{
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[MakeArrow(TEXT("<"), -1)];
	}
	if (bHasValue)
	{
		TSharedRef<SVerticalBox> ValueBox = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock).Text(InArgs._Value).Font(Font).ColorAndOpacity_Lambda(RowTextColor)
			];
		if (InArgs._Fraction)
		{
			const TFunction<float()> Fraction = InArgs._Fraction;
			ValueBox->AddSlot().AutoHeight().Padding(8.0f, 2.0f, 8.0f, 0.0f)
			[
				SNew(SBox).HeightOverride(5.0f)
				[
					SNew(SProgressBar)
					.FillImage(FAppStyle::GetBrush("WhiteBrush"))
					.Percent_Lambda([Fraction]() { return TOptional<float>(Fraction()); })
					.FillColorAndOpacity(FLinearColor(0.95f, 0.78f, 0.35f))
				]
			];
		}
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(ValueWidth)[ValueBox]
		];
	}
	if (!InArgs._SecondValue.IsEmpty())
	{
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(ValueWidth).HAlign(HAlign_Center)
			[
				SNew(STextBlock).Text(InArgs._SecondValue).Font(Font).ColorAndOpacity_Lambda(RowTextColor)
			]
		];
	}
	if (bStepper)
	{
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[MakeArrow(TEXT(">"), 1)];
	}

	ChildSlot
	[
		SNew(SBox).MinDesiredHeight(34.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
			.BorderBackgroundColor_Lambda([this]()
			{
				return FSlateColor(HasKeyboardFocus() ? FocusedRowColor : RowColor);
			})
			.VAlign(VAlign_Center)
			.Padding(FMargin(12.0f, 4.0f))
			[
				Line
			]
		]
	];
}

TSharedRef<SWidget> SGrimVaultMenuRow::MakeArrow(const TCHAR* Glyph, int32 Direction)
{
	return SNew(SButton)
		.IsFocusable(false)
		.ContentPadding(FMargin(10.0f, 0.0f))
		.OnClicked_Lambda([this, Direction]()
		{
			OnStep.ExecuteIfBound(Direction);
			return FReply::Handled();
		})
		[
			SNew(STextBlock)
			.Text(FText::FromString(Glyph))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
		];
}

void SGrimVaultMenuRow::Activate()
{
	// The handler may rebuild the page and drop this row.
	const TSharedRef<SWidget> KeepAlive = AsShared();
	if (OnActivate.IsBound())
	{
		OnActivate.Execute();
	}
	else
	{
		OnStep.ExecuteIfBound(1);
	}
}

FNavigationReply SGrimVaultMenuRow::OnNavigation(const FGeometry& MyGeometry, const FNavigationEvent& InNavigationEvent)
{
	const EUINavigation Direction = InNavigationEvent.GetNavigationType();
	if (Direction == EUINavigation::Left || Direction == EUINavigation::Right)
	{
		OnStep.ExecuteIfBound(Direction == EUINavigation::Left ? -1 : 1);
		return FNavigationReply::Stop();
	}
	if (Direction == EUINavigation::Up || Direction == EUINavigation::Down)
	{
		const TSharedPtr<SWidget> Next = OnNeighbour.IsBound()
			? OnNeighbour.Execute(this, Direction == EUINavigation::Up ? -1 : 1)
			: nullptr;
		return Next.IsValid() ? FNavigationReply::Explicit(Next) : FNavigationReply::Stop();
	}
	return FNavigationReply::Stop();
}

FReply SGrimVaultMenuRow::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (FSlateApplication::Get().GetNavigationActionFromKey(InKeyEvent) == EUINavigationAction::Accept)
	{
		if (!InKeyEvent.IsRepeat())
		{
			Activate();
		}
		return FReply::Handled();
	}
	// Turns arrows, D-pad and stick into OnNavigation.
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

FReply SGrimVaultMenuRow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	return FReply::Handled().CaptureMouse(AsShared()).SetUserFocus(AsShared(), EFocusCause::Mouse);
}

FReply SGrimVaultMenuRow::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!HasMouseCapture())
	{
		return FReply::Handled();
	}
	// On release, so the click that resumes never reaches the game as an attack. Values change on their arrows.
	if (OnActivate.IsBound() && MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
	{
		const TSharedRef<SWidget> KeepAlive = AsShared();
		const FReply Reply = FReply::Handled().ReleaseMouseCapture();
		Activate();
		return Reply;
	}
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SGrimVaultMenuRow::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Movement, not mere hovering: a still cursor must not steal focus while a gamepad scrolls the list.
	if (!MouseEvent.GetCursorDelta().IsZero() && IsEnabled() && !HasKeyboardFocus())
	{
		return FReply::Unhandled().SetUserFocus(AsShared(), EFocusCause::Mouse);
	}
	return FReply::Unhandled();
}
