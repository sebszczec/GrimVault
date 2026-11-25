// Fill out your copyright notice in the Description page of Project Settings.


#include "GrimVaultGameModeBase.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "DungeonLevelActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultHUD.h"
#include "GrimVaultPlayerController.h"
#include "GrimVaultStairs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	// Height of the pawn's centre above the floor: capsule half height plus a small gap.
	constexpr float SpawnHeight = 110.0f;

	// Sun in lux, sky light scale, and the manual exposure bias (EV). The blue-tinted sun is dim (about a
	// quarter of its lux after the tint), so unlit floor reads as dim cold stone, while torches (about 10 lux
	// at 2 m) and the hero's lantern are the real light; the sun casts no shadows, so shadows come from them.
	constexpr float SunIntensity = 4.0f;
	constexpr float SkyIntensity = 1.5f;
	constexpr float ExposureBias = 0.0f;

	// Cathedral mood: the light that fills the dark is cold Crypt Blue, so the darkness reads blue-black
	// and only the torches and the lantern are warm. Saturation is pulled down to mute the amber pools.
	const FLinearColor AmbientColor(0.42f, 0.52f, 0.85f);
	constexpr float Saturation = 0.85f;
}

AGrimVaultGameModeBase::AGrimVaultGameModeBase()
{
	DefaultPawnClass = AGrimVaultCharacter::StaticClass();
	PlayerControllerClass = AGrimVaultPlayerController::StaticClass();
	HUDClass = AGrimVaultHUD::StaticClass();
}

void AGrimVaultGameModeBase::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	FString CommandLinePath;
	if (FParse::Value(FCommandLine::Get(), TEXT("DungeonLevel="), CommandLinePath))
	{
		LevelPath = CommandLinePath;
	}

	UWorld* World = GetWorld();
	if (!TActorIterator<ADirectionalLight>(World))
	{
		SpawnLighting();
	}
	ApplyLighting();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Use the dungeon placed in the map (so it shows in the editor); spawn one only when there is none.
	TActorIterator<ADungeonLevelActor> Placed(World);
	if (Placed)
	{
		Dungeon = *Placed;
		if (!CommandLinePath.IsEmpty())
		{
			Dungeon->LevelPath = LevelPath;
		}
	}
	else
	{
		Dungeon = World->SpawnActor<ADungeonLevelActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		Dungeon->LevelPath = LevelPath;
		Dungeon->MappingPath = MappingPath;
		Dungeon->CellSize = CellSize;
	}
	// Rebuild even a placed dungeon, so Play always uses the current JSON files.
	Dungeon->Rebuild();

	Start = GetWorld()->SpawnActor<APlayerStart>(GetStartLocation(), FRotator::ZeroRotator, Params);
}

AActor* AGrimVaultGameModeBase::ChoosePlayerStart_Implementation(AController* Player)
{
	return Start ? Start.Get() : Super::ChoosePlayerStart_Implementation(Player);
}

void AGrimVaultGameModeBase::RebuildDungeon(APawn* Player)
{
	if (!Dungeon)
	{
		return;
	}
	Dungeon->Rebuild();
	const FVector Location = GetStartLocation();
	if (Start)
	{
		Start->SetActorLocation(Location);
	}
	if (Player)
	{
		Player->TeleportTo(Location, Player->GetActorRotation());
	}
}

FVector AGrimVaultGameModeBase::GetStartLocation() const
{
	if (Dungeon && Dungeon->HasPlayerStart())
	{
		FVector Location = Dungeon->GetPlayerStartLocation();
		// The start marker sits on the up stairs, whose model covers the cells around it: start at their foot
		// instead, on the first cell past the footprint the bottom step faces.
		const FIntPoint Cell = Dungeon->WorldToCell(Location);
		for (TActorIterator<AGrimVaultStairs> It(GetWorld()); It; ++It)
		{
			if (Dungeon->WorldToCell(It->GetActorLocation()) == Cell)
			{
				const FVector Foot = It->GetFootDirection();
				const FVector Reach = It->GetFootprint().GetExtent() * Foot.GetAbs();
				const int32 Cells = FMath::Max(1, FMath::CeilToInt((Reach.X + Reach.Y + FootClearance) / Dungeon->CellSize));
				Location = Dungeon->CellCentre(Dungeon->WorldToCell(It->GetActorLocation() + Foot * Cells * Dungeon->CellSize));
				break;
			}
		}
		return Location + FVector(0.0f, 0.0f, SpawnHeight);
	}
	const FIntPoint Grid = Dungeon ? Dungeon->GetGridSize() : FIntPoint::ZeroValue;
	const float Cell = Dungeon ? Dungeon->CellSize : CellSize;
	return FVector(Grid.X * Cell * 0.5f, Grid.Y * Cell * 0.5f, 2000.0f);
}

void AGrimVaultGameModeBase::SpawnLighting()
{
	// Only for maps without lights; /Game/Maps/Dungeon has the same lights placed in it.
	UWorld* World = GetWorld();

	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0.0f, 0.0f, 5000.0f), FRotator(-55.0f, 35.0f, 0.0f));
	UDirectionalLightComponent* SunLight = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
	SunLight->SetMobility(EComponentMobility::Movable);
	SunLight->SetAtmosphereSunLight(true);

	AActor* Atmosphere = World->SpawnActor<ASkyAtmosphere>();
	if (Atmosphere)
	{
		Atmosphere->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	}

	ASkyLight* Sky = World->SpawnActor<ASkyLight>();
	USkyLightComponent* SkyLight = Sky->GetLightComponent();
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->RecaptureSky();
}

void AGrimVaultGameModeBase::ApplyLighting()
{
	// Also for the lights placed in /Game/Maps/Dungeon, so the values here win over what the map saved.
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		ULightComponent* SunLight = It->GetLightComponent();
		SunLight->SetIntensity(SunIntensity);
		SunLight->SetLightColor(AmbientColor);
		SunLight->SetCastShadows(false);
	}
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		USkyLightComponent* SkyLight = It->GetLightComponent();
		SkyLight->SetIntensity(SkyIntensity);
		SkyLight->SetLightColor(AmbientColor);
		SkyLight->SetCastShadows(false);
	}

	// Fixed exposure: auto exposure adapts to the dark sky around the level and washes the dungeon out.
	APostProcessVolume* PostProcess = nullptr;
	for (TActorIterator<APostProcessVolume> It(GetWorld()); It && !PostProcess; ++It)
	{
		PostProcess = It->bUnbound ? *It : nullptr;
	}
	if (!PostProcess)
	{
		PostProcess = GetWorld()->SpawnActor<APostProcessVolume>();
		PostProcess->bUnbound = true;
	}
	FPostProcessSettings& Settings = PostProcess->Settings;
	Settings.bOverride_AutoExposureMethod = true;
	Settings.AutoExposureMethod = AEM_Manual;
	Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Settings.AutoExposureApplyPhysicalCameraExposure = false;
	Settings.bOverride_AutoExposureBias = true;
	Settings.AutoExposureBias = ExposureBias;
	Settings.bOverride_ColorSaturation = true;
	Settings.ColorSaturation = FVector4(Saturation, Saturation, Saturation, 1.0f);
	Settings.bOverride_VignetteIntensity = true;
	Settings.VignetteIntensity = 0.6f;
}
