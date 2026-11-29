// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SEditableTextBox;
class SScrollBox;

/** Slate panel of the developer console: a scrolling log with a one-line input box below it. */
class SGrimVaultConsole : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnSubmit, const FString&);

	SLATE_BEGIN_ARGS(SGrimVaultConsole) {}
		/** Enter pressed on a non-empty line. */
		SLATE_EVENT(FOnSubmit, OnSubmit)
		/** Tilde or Escape pressed. */
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void AddLine(const FString& Line, const FLinearColor& Color);

	/**
	 * Gives the input box keyboard focus. Slate may move focus again while the opening key event is still being
	 * handled, so the request is retried every frame until the input box (or its text) really holds the focus.
	 */
	void FocusInput();

	virtual bool SupportsKeyboardFocus() const override { return true; }
	/** Whoever focuses the console as a whole (input mode, clicks on the log) ends up typing in the input line. */
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void HandleTextChanged(const FText& Text);
	void HandleTextCommitted(const FText& Text, ETextCommit::Type CommitType);

	/** Moves through the submitted lines: Delta -1 is older, +1 is newer. */
	void StepHistory(int32 Delta);

	FOnSubmit OnSubmit;
	FSimpleDelegate OnClose;

	TSharedPtr<SEditableTextBox> InputBox;
	TSharedPtr<SScrollBox> LogBox;

	TArray<FString> History;
	int32 HistoryIndex = 0;

	bool bFocusPending = false;
};
