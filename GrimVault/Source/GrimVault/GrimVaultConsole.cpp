// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultConsole.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GrimVaultCharacter.h"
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

void UGrimVaultConsole::BeginDestroy()
{
	Widget.Reset();
	Super::BeginDestroy();
}
