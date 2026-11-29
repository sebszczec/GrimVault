// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GrimVaultItem.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class AGrimVaultCharacter;
class SBox;
class SButton;

enum class EGrimVaultCharacterTab : uint8
{
	/** Level and attribute points. */
	Sheet,
	/** Worn gear and backpack. */
	Equipment,
};

/**
 * Full-screen character window: two tabs (character sheet with level-up points, equipment with backpack) that share
 * one statistics panel on the right. Keys: C / I switch to (or close) a tab; Esc closes. Gamepad: LB / RB switch tabs,
 * D-pad / stick navigate, A selects, B or Start closes.
 */
class SGrimVaultCharacterWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGrimVaultCharacterWindow) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AGrimVaultCharacter>, Hero)
		SLATE_ARGUMENT(EGrimVaultCharacterTab, Tab)
		/** The window wants to be closed (Esc, B, Start, or the active tab's key). */
		SLATE_EVENT(FSimpleDelegate, OnClose)
		/** Tilde pressed: the owner closes the window and opens the developer console. */
		SLATE_EVENT(FSimpleDelegate, OnOpenConsole)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	EGrimVaultCharacterTab GetTab() const { return Tab; }
	void SetTab(EGrimVaultCharacterTab NewTab);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	/** Keys of the focusable buttons, so gamepad focus survives a rebuild. */
	static constexpr int32 TabKeyBase = 300;
	static constexpr int32 AttributeKeyBase = 200;
	static constexpr int32 EquipKeyBase = 100;

	void RebuildContent();
	TSharedRef<SWidget> BuildSheet();
	TSharedRef<SWidget> BuildEquipment();
	TSharedRef<SWidget> MakeTabButton(const TAttribute<FText>& Label,EGrimVaultCharacterTab ForTab, int32 Key);
	TSharedRef<SWidget> MakeItemButton(int32 Key, const FString& Title, const FString& Subtitle, const FString& Tooltip, float Width, float Height, FOnClicked OnClicked);
	TSharedRef<SWidget> MakeAttributeRow(const FString& Label, EGrimVaultStat Stat, int32 Key);
	void FocusKey(int32 Key);
	int32 GetFocusedKey() const;

	TWeakObjectPtr<AGrimVaultCharacter> Hero;
	EGrimVaultCharacterTab Tab = EGrimVaultCharacterTab::Sheet;
	FSimpleDelegate OnClose;
	FSimpleDelegate OnOpenConsole;

	TSharedPtr<SBox> Content;
	TMap<int32, TWeakPtr<SButton>> Buttons;
	uint32 BuiltRevision = 0;
};
