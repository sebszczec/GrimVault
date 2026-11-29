// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class AGrimVaultCharacter;

/**
 * The hero's statistics (attributes, life, mana, damage, crit, armor, resistance...), shared by the character sheet
 * and the equipment view. Values are read live every frame, so it never needs a manual refresh.
 */
class SGrimVaultStatsPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGrimVaultStatsPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AGrimVaultCharacter>, Hero)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	void AddHeader(const FString& Title);
	void AddRow(const FString& Label, TFunction<FString()> Value);

	TWeakObjectPtr<AGrimVaultCharacter> Hero;
	TSharedPtr<class SVerticalBox> Rows;
};
