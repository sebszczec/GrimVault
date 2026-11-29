// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GrimVaultConsole.generated.h"

class AGrimVaultPlayerController;
class SGrimVaultConsole;

/**
 * In-game developer console opened with the tilde key (owned by AGrimVaultPlayerController).
 * Commands are registered by name in RegisterBuiltinCommands(); adding one is a single RegisterCommand call.
 */
UCLASS()
class GRIMVAULT_API UGrimVaultConsole : public UObject
{
	GENERATED_BODY()

public:
	using FCommandFunc = TFunction<void(const TArray<FString>& Args)>;

	/** Binds the console to its controller and registers the built-in commands. */
	void Init(AGrimVaultPlayerController* InOwner);

	void Toggle();
	void Open();
	void Close();
	bool IsOpen() const { return bOpen; }

	/** Runs one input line: the first word is the command name, the rest are its arguments. */
	void Execute(const FString& Line);

	/** Appends a line to the console log (and to the output log). */
	void Print(const FString& Line);
	void PrintError(const FString& Line);

	void RegisterCommand(const FString& Name, const FString& Help, FCommandFunc Func);

	virtual void BeginDestroy() override;

private:
	struct FCommand
	{
		FString Help;
		FCommandFunc Func;
	};

	void RegisterBuiltinCommands();
	void CmdHelp();
	void CmdStats();
	void CmdLevelUp(const TArray<FString>& Args);
	void CmdGive(const TArray<FString>& Args);
	void CmdXp();
	void CmdGiveXp(const TArray<FString>& Args);
	void AddLine(const FString& Line, const FLinearColor& Color);

	UPROPERTY(Transient)
	TObjectPtr<AGrimVaultPlayerController> Owner;

	TMap<FString, FCommand> Commands;
	TSharedPtr<SGrimVaultConsole> Widget;
	bool bOpen = false;
};
