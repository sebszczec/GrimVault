// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultConsole.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultInventoryComponent.h"
#include "GrimVaultItem.h"
#include "GrimVaultPlayerController.h"
#include "GrimVaultStatsComponent.h"
#include "SGrimVaultConsole.h"

namespace
{
	const FLinearColor TextColor(0.85f, 0.85f, 0.85f);
	const FLinearColor InputColor(0.55f, 0.8f, 1.0f);
	const FLinearColor ErrorColor(1.0f, 0.4f, 0.35f);

	// Above the HUD and on-screen debug messages.
	constexpr int32 ViewportZOrder = 1000;
}

void UGrimVaultConsole::Init(AGrimVaultPlayerController* InOwner)
{
	Owner = InOwner;
	RegisterBuiltinCommands();
}

void UGrimVaultConsole::RegisterBuiltinCommands()
{
	RegisterCommand(TEXT("help"), TEXT("lists the available commands"), [this](const TArray<FString>&) { CmdHelp(); });
	RegisterCommand(TEXT("stats"), TEXT("shows the hero statistics"), [this](const TArray<FString>&) { CmdStats(); });
	RegisterCommand(TEXT("levelup"), TEXT("levelup [n]: raises the hero level by n (default 1) and grants the attribute points"), [this](const TArray<FString>& Args) { CmdLevelUp(Args); });
	RegisterCommand(TEXT("xp"), TEXT("shows the hero level and experience"), [this](const TArray<FString>&) { CmdXp(); });
	RegisterCommand(TEXT("givexp"), TEXT("givexp <n>: gives the hero n experience (levels up as needed)"), [this](const TArray<FString>& Args) { CmdGiveXp(Args); });
	RegisterCommand(TEXT("give"), TEXT("give <helm|chest|gloves|boots|ring|amulet>: adds a test item to the backpack"), [this](const TArray<FString>& Args) { CmdGive(Args); });
}

void UGrimVaultConsole::RegisterCommand(const FString& Name, const FString& Help, FCommandFunc Func)
{
	Commands.Add(Name.ToLower(), FCommand{ Help, MoveTemp(Func) });
}

void UGrimVaultConsole::Toggle()
{
	if (bOpen)
	{
		Close();
	}
	else
	{
		Open();
	}
}

void UGrimVaultConsole::Open()
{
	UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (bOpen || !Viewport)
	{
		return;
	}

	if (!Widget.IsValid())
	{
		Widget = SNew(SGrimVaultConsole)
			.OnSubmit_UObject(this, &UGrimVaultConsole::Execute)
			.OnClose_UObject(this, &UGrimVaultConsole::Close);
		Print(TEXT("GrimVault console. Type 'help' for the list of commands."));
	}

	Viewport->AddViewportWidgetContent(Widget.ToSharedRef(), ViewportZOrder);
	bOpen = true;

	// Stop the hero: keys held while the console opens would never see their release.
	Owner->FlushPressedKeys();
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(Widget);
	Owner->SetInputMode(InputMode);
	Widget->FocusInput();
}

void UGrimVaultConsole::Close()
{
	if (!bOpen)
	{
		return;
	}
	bOpen = false;

	if (Owner)
	{
		if (UWorld* World = Owner->GetWorld())
		{
			if (UGameViewportClient* Viewport = World->GetGameViewport())
			{
				Viewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
			}
		}

		// Opened over the character window: hand the input back to it.
		if (Owner->IsCharacterWindowOpen())
		{
			Owner->FocusCharacterWindow();
			return;
		}

		// Same input mode as AGrimVaultPlayerController::BeginPlay.
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockInFullscreen);
		InputMode.SetHideCursorDuringCapture(false);
		Owner->SetInputMode(InputMode);
	}
}

void UGrimVaultConsole::Execute(const FString& Line)
{
	AddLine(FString::Printf(TEXT("> %s"), *Line), InputColor);

	TArray<FString> Args;
	Line.ParseIntoArrayWS(Args);
	if (Args.IsEmpty())
	{
		return;
	}

	const FString Name = Args[0].ToLower();
	Args.RemoveAt(0);

	if (const FCommand* Command = Commands.Find(Name))
	{
		Command->Func(Args);
	}
	else
	{
		PrintError(FString::Printf(TEXT("Unknown command '%s'. Type 'help' for the list of commands."), *Name));
	}
}

void UGrimVaultConsole::Print(const FString& Line)
{
	AddLine(Line, TextColor);
}

void UGrimVaultConsole::PrintError(const FString& Line)
{
	AddLine(Line, ErrorColor);
}

void UGrimVaultConsole::AddLine(const FString& Line, const FLinearColor& Color)
{
	UE_LOG(LogTemp, Log, TEXT("Console: %s"), *Line);
	if (Widget.IsValid())
	{
		Widget->AddLine(Line, Color);
	}
}

void UGrimVaultConsole::CmdHelp()
{
	TArray<FString> Names;
	Commands.GetKeys(Names);
	Names.Sort();
	for (const FString& Name : Names)
	{
		Print(FString::Printf(TEXT("  %s - %s"), *Name, *Commands[Name].Help));
	}
}

void UGrimVaultConsole::CmdStats()
{
	const AGrimVaultCharacter* Hero = Owner ? Cast<AGrimVaultCharacter>(Owner->GetPawn()) : nullptr;
	if (!Hero)
	{
		PrintError(TEXT("No hero to show stats for."));
		return;
	}

	const FString Text = Hero->GetStats()->DescribeStats(Hero->GetBaseDamage() + Hero->GetWeaponDamage());
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines)
	{
		Print(Line);
	}
}

void UGrimVaultConsole::CmdLevelUp(const TArray<FString>& Args)
{
	AGrimVaultCharacter* Hero = Owner ? Cast<AGrimVaultCharacter>(Owner->GetPawn()) : nullptr;
	if (!Hero)
	{
		PrintError(TEXT("No hero to level up."));
		return;
	}

	int32 Levels = 1;
	if (!Args.IsEmpty() && (!Args[0].IsNumeric() || (Levels = FCString::Atoi(*Args[0])) < 1))
	{
		PrintError(TEXT("Usage: levelup [n] with n a positive whole number."));
		return;
	}

	UGrimVaultStatsComponent* Stats = Hero->GetStats();
	const int32 Before = Stats->GetLevel();
	Stats->SetLevel(Before + Levels);
	if (Stats->GetLevel() == Before)
	{
		Print(FString::Printf(TEXT("Already at the maximum level (%d)."), Before));
		return;
	}
	Print(FString::Printf(TEXT("Level %d -> %d. Unspent attribute points: %d (open the character sheet with C)."),
		Before, Stats->GetLevel(), Stats->GetUnspentPoints()));
}

void UGrimVaultConsole::CmdXp()
{
	const AGrimVaultCharacter* Hero = Owner ? Cast<AGrimVaultCharacter>(Owner->GetPawn()) : nullptr;
	if (!Hero)
	{
		PrintError(TEXT("No hero."));
		return;
	}

	const UGrimVaultStatsComponent* Stats = Hero->GetStats();
	if (Stats->GetExperienceToNextLevel() > 0)
	{
		Print(FString::Printf(TEXT("Level %d, XP %d / %d (%.1f%%), unspent points: %d"), Stats->GetLevel(), Stats->GetExperience(),
			Stats->GetExperienceToNextLevel(), Stats->GetExperiencePercent() * 100.0f, Stats->GetUnspentPoints()));
	}
	else
	{
		Print(FString::Printf(TEXT("Level %d (max level), unspent points: %d"), Stats->GetLevel(), Stats->GetUnspentPoints()));
	}
}

void UGrimVaultConsole::CmdGiveXp(const TArray<FString>& Args)
{
	AGrimVaultCharacter* Hero = Owner ? Cast<AGrimVaultCharacter>(Owner->GetPawn()) : nullptr;
	if (!Hero)
	{
		PrintError(TEXT("No hero to give experience to."));
		return;
	}
	if (Args.IsEmpty() || !Args[0].IsNumeric() || FCString::Atoi(*Args[0]) < 1)
	{
		PrintError(TEXT("Usage: givexp <n> with n a positive whole number."));
		return;
	}

	UGrimVaultStatsComponent* Stats = Hero->GetStats();
	const int32 Before = Stats->GetLevel();
	Stats->AddExperience(FCString::Atoi(*Args[0]));
	Print(FString::Printf(TEXT("Level %d -> %d, XP %d / %d."), Before, Stats->GetLevel(), Stats->GetExperience(), Stats->GetExperienceToNextLevel()));
}

void UGrimVaultConsole::CmdGive(const TArray<FString>& Args)
{
	AGrimVaultCharacter* Hero = Owner ? Cast<AGrimVaultCharacter>(Owner->GetPawn()) : nullptr;
	if (!Hero)
	{
		PrintError(TEXT("No hero to give an item to."));
		return;
	}

	FGrimVaultItem Item;
	if (Args.IsEmpty() || !FGrimVaultItem::MakeTestItem(Args[0], Item))
	{
		PrintError(FString::Printf(TEXT("Usage: give <%s>"), *FString::Join(FGrimVaultItem::TestItemIds(), TEXT("|"))));
		return;
	}

	if (Hero->GetInventory()->AddItem(Item))
	{
		Print(FString::Printf(TEXT("Added %s to the backpack (open it with I)."), *Item.Name));
	}
	else
	{
		PrintError(TEXT("The backpack is full."));
	}
}

void UGrimVaultConsole::BeginDestroy()
{
	Widget.Reset();
	Super::BeginDestroy();
}
