// Fill out your copyright notice in the Description page of Project Settings.


#include "GrimVaultGameModeBase.h"

#include "GrimVaultGameUserSettings.h"

#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "DungeonLevelActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "GrimVaultAudio.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultElementalStrikeWave.h"
#include "GrimVaultEnemy.h"
#include "GrimVaultFireGolem.h"
#include "GrimVaultHUD.h"
#include "GrimVaultLavaPool.h"
#include "GrimVaultOrb.h"
#include "GrimVaultPlayerController.h"
#include "GrimVaultStairs.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	// Height of the pawn's centre above the floor: capsule half height plus a small gap.
	constexpr float SpawnHeight = 200.0f;

	// Moon in lux, sky light scale, and the manual exposure bias (EV). The blue-tinted moon is dim (about a
	// quarter of its lux after the tint), so unlit floor reads as dim cold stone, while torches (about 10 lux
	// at 2 m) are the real light. The moon casts soft shadows from high up, off to the side of the camera
	// (yaw 45), so the walls throw dark bands across the floor; the sky only fills those, and is shadowed
	// too, so Lumen keeps corners and corridors darker than open floor.
	constexpr float SunIntensity = 2.6f;
	const FRotator SunRotation(-60.0f, 100.0f, 0.0f);
	constexpr float SunSourceAngle = 16.0f;
	constexpr float SkyIntensity = 0.85f;
	constexpr float ExposureBias = 0.0f;
	// The moon hardly lights the fog, or the whole volume would glow evenly; the torches light it (see AGrimVaultTorch).
	constexpr float SunFogScattering = 0.3f;

	// A thin, cold haze that thickens towards the floor. Its own colour is near black, so the volumetric part
	// (light from the torches scattered in the air) does the work, not a flat grey veil.
	constexpr float FogDensity = 0.065f;
	constexpr float FogHeightFalloff = 0.38f;
	const FLinearColor FogColor(0.010f, 0.013f, 0.022f);
	constexpr float VolumetricFogExtinction = 1.0f;
	constexpr float VolumetricFogDistance = 6000.0f;

	// Cathedral mood: the light that fills the dark is cold Crypt Blue, so the darkness reads blue-black
	// and only the torches are warm. Saturation is pulled down to mute the amber pools.
	const FLinearColor AmbientColor(0.42f, 0.52f, 0.85f);
	constexpr float Saturation = 0.85f;
	// Fine grain against banding in the dark gradients; the player can turn it off.
	constexpr float FilmGrainStrength = 0.1f;
}

AGrimVaultGameModeBase::AGrimVaultGameModeBase()
{
	DefaultPawnClass = AGrimVaultCharacter::StaticClass();
	PlayerControllerClass = AGrimVaultPlayerController::StaticClass();
	HUDClass = AGrimVaultHUD::StaticClass();
	DefaultEnemyClass = AGrimVaultFireGolem::StaticClass();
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
		const auto Missing = [](const FString& Path)
		{
			const FString Full = FPaths::IsRelative(Path) ? FPaths::Combine(FPaths::ProjectDir(), Path) : Path;
			return !IFileManager::Get().FileExists(*Full);
		};
		if (!CommandLinePath.IsEmpty() || Missing(Dungeon->LevelPath))
		{
			Dungeon->LevelPath = LevelPath;
		}
		if (Missing(Dungeon->MappingPath))
		{
			Dungeon->MappingPath = MappingPath;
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
	PlaceStartDecal(Start->GetActorLocation());
	SpawnEnemies();
	SpawnOrbs();
}

void AGrimVaultGameModeBase::BeginPlay()
{
	Super::BeginPlay();
	if (!DungeonAmbienceAudio)
	{
		DungeonAmbienceAudio = GrimVaultAudio::SpawnLoop2D(this, EGrimVaultSound::AmbDungeonLoop, 0.32f);
	}
	if (!CathedralMusicAudio && MusicVolume > 0.0f)
	{
		CathedralMusicAudio = GrimVaultAudio::SpawnLoop2D(this, EGrimVaultSound::MusCathedralLoop, MusicVolume);
	}
	UE_LOG(LogTemp, Log, TEXT("Audio loops started: Music=%s (vol=%.2f), Ambience=%s"),
		CathedralMusicAudio ? TEXT("OK") : TEXT("FAILED"),
		MusicVolume,
		DungeonAmbienceAudio ? TEXT("OK") : TEXT("FAILED"));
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
	ClearEnemies();
	ClearOrbs();
	Dungeon->Rebuild();
	const FVector Location = GetStartLocation();
	PlaceStartDecal(Location);
	if (Start)
	{
		Start->SetActorLocation(Location);
	}
	if (Player)
	{
		if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(Player))
		{
			Hero->Revive();
		}
		Player->TeleportTo(Location, Player->GetActorRotation());
	}
	SpawnEnemies();
	SpawnOrbs();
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

void AGrimVaultGameModeBase::ClearEnemies()
{
	for (AGrimVaultEnemy* Enemy : SpawnedEnemies)
	{
		if (IsValid(Enemy))
		{
			Enemy->Destroy();
		}
	}
	SpawnedEnemies.Reset();

	if (UWorld* World = GetWorld())
	{
		TArray<AGrimVaultEnemy*> Remaining;
		for (TActorIterator<AGrimVaultEnemy> It(World); It; ++It)
		{
			Remaining.Add(*It);
		}
		for (AGrimVaultEnemy* Enemy : Remaining)
		{
			if (IsValid(Enemy))
			{
				Enemy->Destroy();
			}
		}

		TArray<AGrimVaultLavaPool*> Pools;
		for (TActorIterator<AGrimVaultLavaPool> It(World); It; ++It)
		{
			Pools.Add(*It);
		}
		for (AGrimVaultLavaPool* Pool : Pools)
		{
			if (IsValid(Pool))
			{
				Pool->Destroy();
			}
		}

		TArray<AGrimVaultElementalStrikeWave*> Waves;
		for (TActorIterator<AGrimVaultElementalStrikeWave> It(World); It; ++It)
		{
			Waves.Add(*It);
		}
		for (AGrimVaultElementalStrikeWave* Wave : Waves)
		{
			if (IsValid(Wave))
			{
				Wave->Destroy();
			}
		}
	}
}

void AGrimVaultGameModeBase::SpawnEnemies()
{
	UWorld* World = GetWorld();
	if (!World || !Dungeon || !DefaultEnemyClass)
	{
		return;
	}

	const TArray<FVector> Spawns = Dungeon->GetMarkerLocations(TEXT("monster_pack"));
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	const int32 PackMax = FMath::Max(PackSizeMin, PackSizeMax);
	for (const FVector& Point : Spawns)
	{
		const FIntPoint SpawnCell = Dungeon->WorldToCell(Point);
		FVector OpenDirection = FVector::ZeroVector;
		for (int32 DY = -2; DY <= 2; ++DY)
		{
			for (int32 DX = -2; DX <= 2; ++DX)
			{
				if (DX == 0 && DY == 0)
				{
					continue;
				}
				const FIntPoint Neighbor = SpawnCell + FIntPoint(DX, DY);
				if (Dungeon->IsWalkable(Neighbor))
				{
					OpenDirection += Dungeon->CellCentre(Neighbor) - Point;
				}
			}
		}
		OpenDirection.Z = 0.0;
		const FRotator SpawnRotation = OpenDirection.IsNearlyZero() ? FRotator::ZeroRotator : OpenDirection.Rotation();

		// The first member stands on the marker, the rest are scattered around it on walkable floor.
		const int32 PackSize = FMath::RandRange(PackSizeMin, PackMax);
		TArray<FVector> Members;
		for (int32 Index = 0; Index < PackSize; ++Index)
		{
			FVector Spot = Point;
			if (Index > 0)
			{
				for (int32 Attempt = 0; Attempt < 12; ++Attempt)
				{
					const FVector2D Offset = FMath::RandPointInCircle(PackRadius);
					const FVector Candidate = Point + FVector(Offset.X, Offset.Y, 0.0f);
					if (!Dungeon->IsWalkable(Dungeon->WorldToCell(Candidate)))
					{
						continue;
					}
					const bool bCrowded = Members.ContainsByPredicate([&](const FVector& Other)
					{
						return FVector::Dist2D(Other, Candidate) < PackMinSpacing;
					});
					if (!bCrowded)
					{
						Spot = Candidate;
						break;
					}
				}
				if (Spot.Equals(Point))
				{
					continue; // No room left in this pack.
				}
			}
			Members.Add(Spot);

			const FVector SpawnLocation = Spot + FVector(0.0f, 0.0f, SpawnHeight);
			FRotator MemberRotation = SpawnRotation;
			MemberRotation.Yaw += FMath::FRandRange(-30.0f, 30.0f);

			if (AGrimVaultEnemy* Enemy = World->SpawnActor<AGrimVaultEnemy>(DefaultEnemyClass, SpawnLocation, MemberRotation, SpawnParams))
			{
				Enemy->ApplyDifficulty(EnemyHealthScale, EnemyDamageScale);
				Enemy->InitializeAtSpawn(SpawnLocation, MemberRotation, Dungeon);
				SpawnedEnemies.Add(Enemy);
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("Spawned %d enemies in %d packs on monster_pack markers"), SpawnedEnemies.Num(), Spawns.Num());
}

void AGrimVaultGameModeBase::SpawnOrb(const FVector& Location, bool bHealth)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AGrimVaultOrb* Orb = World->SpawnActor<AGrimVaultOrb>(Location, FRotator::ZeroRotator, Params))
	{
		Orb->Configure(bHealth ? EGrimVaultOrbType::Health : EGrimVaultOrbType::Mana, OrbAmount);
	}
}

void AGrimVaultGameModeBase::SpawnOrbs()
{
	if (!Dungeon || InitialOrbCount <= 0)
	{
		return;
	}

	const FIntPoint StartCell = Dungeon->HasPlayerStart() ? Dungeon->WorldToCell(Dungeon->GetPlayerStartLocation()) : FIntPoint(-1000, -1000);
	const FIntPoint Grid = Dungeon->GetGridSize();
	TArray<FIntPoint> Candidates;
	for (int32 Y = 0; Y < Grid.Y; ++Y)
	{
		for (int32 X = 0; X < Grid.X; ++X)
		{
			const FIntPoint Cell(X, Y);
			if (Dungeon->IsWalkable(Cell) && FMath::Max(FMath::Abs(X - StartCell.X), FMath::Abs(Y - StartCell.Y)) > OrbStartExclusionCells)
			{
				Candidates.Add(Cell);
			}
		}
	}

	// Alternate health and mana so both kinds always turn up.
	const int32 Count = FMath::Min(InitialOrbCount, Candidates.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 Pick = FMath::RandRange(0, Candidates.Num() - 1);
		const FVector Location = Dungeon->CellCentre(Candidates[Pick]);
		Candidates.RemoveAtSwap(Pick);
		SpawnOrb(Location, Index % 2 == 0);
	}
	UE_LOG(LogTemp, Log, TEXT("Spawned %d health/mana orbs"), Count);
}

void AGrimVaultGameModeBase::TrySpawnOrbDrop(const FVector& Location)
{
	UWorld* World = GetWorld();
	if (!World || FMath::FRand() >= OrbDropChance)
	{
		return;
	}
	// Drop onto the floor under the corpse.
	FVector Floor = Location - FVector(0.0f, 0.0f, SpawnHeight);
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Location, Location - FVector(0.0f, 0.0f, 600.0f), ECC_Visibility))
	{
		Floor = Hit.ImpactPoint;
	}
	SpawnOrb(Floor, FMath::FRand() < OrbDropHealthShare);
}

void AGrimVaultGameModeBase::ClearOrbs()
{
	if (UWorld* World = GetWorld())
	{
		TArray<AGrimVaultOrb*> Orbs;
		for (TActorIterator<AGrimVaultOrb> It(World); It; ++It)
		{
			Orbs.Add(*It);
		}
		for (AGrimVaultOrb* Orb : Orbs)
		{
			if (IsValid(Orb))
			{
				Orb->Destroy();
			}
		}
	}
}

void AGrimVaultGameModeBase::PlaceStartDecal(const FVector& StartLocation) const
{
	if (!Dungeon)
	{
		return;
	}
	UDecalComponent* Decal = Dungeon->GetPlayerStartDecal();
	if (!Decal)
	{
		return;
	}
	// Decal axes on the floor: Z is the picture's right, Y its down (see ADungeonLevelActor::AddFloorDecal).
	const FVector Right = Decal->GetUpVector();
	const FVector Down = Decal->GetRightVector();
	const FVector2D Half(Decal->DecalSize.Z, Decal->DecalSize.Y);
	const float FloorZ = Decal->GetComponentLocation().Z;

	TArray<FBox> Stairs;
	for (TActorIterator<AGrimVaultStairs> It(GetWorld()); It; ++It)
	{
		Stairs.Add(It->GetFootprint());
	}
	const FVector ToCamera = -AGrimVaultCharacter::GetPlayCameraRotation().Vector();
	// The hero (about 120 uu wide, 400 uu tall) hides the floor under it and a strip behind it as the camera sees it.
	const FVector2D Behind = -FVector2D(ToCamera).GetSafeNormal() * (400.0 * FVector2D(ToCamera).Size() / ToCamera.Z);
	const FVector2D Hero(StartLocation);
	auto UnderHero = [&](const FVector& Floor)
	{
		const FVector2D P = FVector2D(Floor) - Hero;
		const double T = FMath::Clamp(FVector2D::DotProduct(P, Behind) / Behind.SizeSquared(), 0.0, 1.0);
		return (P - Behind * T).Size() < 120.0;
	};
	FCollisionQueryParams Query(SCENE_QUERY_STAT(StartDecal), false);
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}

	// Candidates and sample points share one lattice along the decal's axes, so each floor point is tested once.
	constexpr float Step = 25.0f;
	constexpr int32 Samples = 7;
	const int32 Reach = FMath::CeilToInt(StartDecalSearch / Step);
	const FIntPoint SampleHalf(FMath::FloorToInt(Half.X * 0.9f / Step), FMath::FloorToInt(Half.Y * 0.9f / Step));
	const FVector Origin(StartLocation.X, StartLocation.Y, FloorZ);
	TMap<FIntPoint, bool> Seen;
	auto IsSeen = [&](FIntPoint Point)
	{
		if (const bool* Known = Seen.Find(Point))
		{
			return *Known;
		}
		const FVector Floor = Origin + Right * (Point.X * Step) + Down * (Point.Y * Step);
		bool bSeen = Dungeon->IsWalkable(Dungeon->WorldToCell(Floor)) && !UnderHero(Floor) &&
			!Stairs.ContainsByPredicate([&Floor](const FBox& Box) { return Box.ExpandBy(10.0).IsInsideXY(Floor); });
		if (bSeen)
		{
			FHitResult Hit;
			const FVector From = Floor + FVector(0.0, 0.0, 2.0);
			bSeen = !GetWorld()->LineTraceSingleByChannel(Hit, From, From + ToCamera * 3000.0, ECC_Visibility, Query);
		}
		Seen.Add(Point, bSeen);
		return bSeen;
	};

	const FVector2D Anchor((StartDecalAnchor.X - 0.5) * 2.0 * Half.X, (StartDecalAnchor.Y - 0.5) * 2.0 * Half.Y);
	FIntPoint Best(0, 0);
	int32 BestSeen = -1;
	double BestDistance = 0.0;
	for (int32 B = -Reach; B <= Reach; ++B)
	{
		for (int32 A = -Reach; A <= Reach; ++A)
		{
			const double Distance = FVector2D(A * Step + Anchor.X, B * Step + Anchor.Y).Size();
			if (Distance > StartDecalSearch)
			{
				continue;
			}
			int32 Count = 0;
			for (int32 J = 0; J < Samples; ++J)
			{
				for (int32 I = 0; I < Samples; ++I)
				{
					const FIntPoint Offset(FMath::RoundToInt((I * 2.0 / (Samples - 1) - 1.0) * SampleHalf.X),
						FMath::RoundToInt((J * 2.0 / (Samples - 1) - 1.0) * SampleHalf.Y));
					Count += IsSeen(FIntPoint(A, B) + Offset) ? 1 : 0;
				}
			}
			if (Count > BestSeen || (Count == BestSeen && Distance < BestDistance))
			{
				Best = FIntPoint(A, B);
				BestSeen = Count;
				BestDistance = Distance;
			}
		}
	}
	Decal->SetWorldLocation(Origin + Right * (Best.X * Step) + Down * (Best.Y * Step));
	UE_LOG(LogTemp, Log, TEXT("Start decal: %d of %d sample points visible, anchor %.0f uu from the start"), BestSeen, Samples * Samples, BestDistance);
}

void AGrimVaultGameModeBase::SpawnLighting()
{
	// Only for maps without lights; /Game/Maps/Dungeon has the same lights placed in it.
	UWorld* World = GetWorld();

	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0.0f, 0.0f, 5000.0f), SunRotation);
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
		UDirectionalLightComponent* SunLight = CastChecked<UDirectionalLightComponent>(It->GetLightComponent());
		SunLight->SetMobility(EComponentMobility::Movable);
		It->SetActorRotation(SunRotation);
		SunLight->SetIntensity(SunIntensity);
		SunLight->SetLightColor(AmbientColor);
		SunLight->SetCastShadows(true);
		SunLight->LightSourceAngle = SunSourceAngle;
		SunLight->SetVolumetricScatteringIntensity(SunFogScattering);
		SunLight->MarkRenderStateDirty();
	}
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		USkyLightComponent* SkyLight = It->GetLightComponent();
		SkyLight->SetIntensity(SkyIntensity);
		SkyLight->SetLightColor(AmbientColor);
		SkyLight->SetCastShadows(true);
	}

	// The floor is at z 0, so the fog is densest at the hero's feet.
	TActorIterator<AExponentialHeightFog> PlacedFog(GetWorld());
	AExponentialHeightFog* Fog = PlacedFog ? *PlacedFog : GetWorld()->SpawnActor<AExponentialHeightFog>(FVector::ZeroVector, FRotator::ZeroRotator);
	UExponentialHeightFogComponent* FogComponent = Fog->GetComponent();
	FogComponent->SetFogDensity(FogDensity);
	FogComponent->SetFogHeightFalloff(FogHeightFalloff);
	FogComponent->SetFogInscatteringColor(FogColor);
	// Without this the fog takes the sky atmosphere's blue, and the void around the level turns bright blue.
	FogComponent->SetSkyAtmosphereAmbientContributionColorScale(FLinearColor::Black);
	// Light scattered forwards, so a flame between the camera and a wall gets a halo.
	FogComponent->SetVolumetricFogScatteringDistribution(0.6f);
	FogComponent->SetVolumetricFog(true);
	FogComponent->SetVolumetricFogExtinctionScale(VolumetricFogExtinction);
	FogComponent->SetVolumetricFogDistance(VolumetricFogDistance);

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

	// Warm/cold split: shadows darker and bluer, highlights (the torch pools) a little warmer, a touch more contrast.
	Settings.bOverride_ColorContrast = true;
	Settings.ColorContrast = FVector4(1.1f, 1.1f, 1.1f, 1.0f);
	Settings.bOverride_ColorGainShadows = true;
	Settings.ColorGainShadows = FVector4(0.9f, 0.93f, 1.05f, 1.0f);
	Settings.bOverride_ColorGainHighlights = true;
	Settings.ColorGainHighlights = FVector4(1.06f, 0.96f, 0.86f, 1.0f);
	// Bloom only on the flames and embers; fine grain against banding in the dark gradients.
	Settings.bOverride_BloomIntensity = true;
	Settings.BloomIntensity = 0.24f;
	Settings.bOverride_FilmGrainIntensity = true;
	Settings.FilmGrainIntensity = FilmGrainStrength;

	LightingVolume = PostProcess;
	ApplyUserVideoSettings();
}

void AGrimVaultGameModeBase::ApplyUserVideoSettings()
{
	const UGrimVaultGameUserSettings* User = UGrimVaultGameUserSettings::Get();
	if (!User || !LightingVolume)
	{
		return;
	}
	FPostProcessSettings& Settings = LightingVolume->Settings;
	Settings.AutoExposureBias = ExposureBias + User->BrightnessOffset;
	Settings.FilmGrainIntensity = User->bFilmGrain ? FilmGrainStrength : 0.0f;
	// On leaves the engine's own amount; only "off" needs an override.
	Settings.bOverride_MotionBlurAmount = !User->bMotionBlur;
	Settings.MotionBlurAmount = 0.0f;
}
