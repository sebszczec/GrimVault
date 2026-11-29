// Fill out your copyright notice in the Description page of Project Settings.

#include "SGrimVaultConsole.h"

#include "Framework/Application/SlateApplication.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr float PanelHeight = 320.0f;
	constexpr int32 MaxLogLines = 200;
}

void SGrimVaultConsole::Construct(const FArguments& InArgs)
{
	OnSubmit = InArgs._OnSubmit;
	OnClose = InArgs._OnClose;

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.82f))
			.Padding(8.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(PanelHeight)
					[
						SAssignNew(LogBox, SScrollBox)
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 6.0f, 0.0f, 0.0f)
				[
					SAssignNew(InputBox, SEditableTextBox)
					.HintText(FText::FromString(TEXT("Type 'help' for the list of commands")))
					.ClearKeyboardFocusOnCommit(false)
					.OnTextChanged(this, &SGrimVaultConsole::HandleTextChanged)
					.OnTextCommitted(this, &SGrimVaultConsole::HandleTextCommitted)
				]
			]
		]
	];
}

void SGrimVaultConsole::AddLine(const FString& Line, const FLinearColor& Color)
{
	LogBox->AddSlot()
	[
		SNew(STextBlock)
		.Text(FText::FromString(Line))
		.ColorAndOpacity(FSlateColor(Color))
		.AutoWrapText(true)
	];

	while (LogBox->GetChildren()->Num() > MaxLogLines)
	{
		LogBox->RemoveSlot(LogBox->GetChildren()->GetChildAt(0));
	}
	LogBox->ScrollToEnd();
}

void SGrimVaultConsole::FocusInput()
{
	bFocusPending = true;
	FSlateApplication::Get().SetKeyboardFocus(InputBox, EFocusCause::SetDirectly);
}

FReply SGrimVaultConsole::OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent)
{
	return FReply::Handled().SetUserFocus(InputBox.ToSharedRef(), InFocusEvent.GetCause());
}

void SGrimVaultConsole::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	if (!bFocusPending)
	{
		return;
	}
	if (FSlateApplication::Get().HasFocusedDescendants(AsShared()))
	{
		bFocusPending = false;
		return;
	}
	FSlateApplication::Get().SetKeyboardFocus(InputBox, EFocusCause::SetDirectly);
}

FReply SGrimVaultConsole::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Tilde || Key == EKeys::Escape)
	{
		OnClose.ExecuteIfBound();
		return FReply::Handled();
	}
	if (Key == EKeys::Up || Key == EKeys::Down)
	{
		StepHistory(Key == EKeys::Up ? -1 : 1);
		return FReply::Handled();
	}
	return SCompoundWidget::OnPreviewKeyDown(MyGeometry, InKeyEvent);
}

void SGrimVaultConsole::HandleTextChanged(const FText& Text)
{
	// The key that opens the console also produces a character; keep it out of the input line.
	FString Line = Text.ToString();
	if (Line.Contains(TEXT("`")) || Line.Contains(TEXT("~")))
	{
		Line.ReplaceInline(TEXT("`"), TEXT(""));
		Line.ReplaceInline(TEXT("~"), TEXT(""));
		InputBox->SetText(FText::FromString(Line));
	}
}

void SGrimVaultConsole::HandleTextCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	if (CommitType != ETextCommit::OnEnter)
	{
		return;
	}

	const FString Line = Text.ToString().TrimStartAndEnd();
	InputBox->SetText(FText::GetEmpty());
	if (Line.IsEmpty())
	{
		return;
	}

	if (History.IsEmpty() || History.Last() != Line)
	{
		History.Add(Line);
	}
	HistoryIndex = History.Num();
	OnSubmit.ExecuteIfBound(Line);

	// Keep typing without clicking the box again.
	FocusInput();
}

void SGrimVaultConsole::StepHistory(int32 Delta)
{
	if (History.IsEmpty())
	{
		return;
	}

	HistoryIndex = FMath::Clamp(HistoryIndex + Delta, 0, History.Num());
	InputBox->SetText(FText::FromString(HistoryIndex < History.Num() ? History[HistoryIndex] : FString()));
}
