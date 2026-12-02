// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GrimVaultGameModeBase.generated.h"

class ADungeonLevelActor;
class AGrimVaultEnemy;
class APlayerStart;
class APostProcessVolume;
class UAudioComponent;

/**
 * Builds the dungeon from a DungeonGenerator template when the game starts and spawns the
 * player at its player_start marker. The level file can be changed with -DungeonLevel=<path>
 * (relative to the project folder).
 */
UCLASS()
class GRIMVAULT_API AGrimVaultGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGrimVaultGameModeBase();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	/** Re-reads the level and mapping files, rebuilds the dungeon and moves the player back to the start. */
	void RebuildDungeon(APawn* Player);

	/** Applies the player's picture options (brightness, film grain, motion blur) to the dungeon's post process. */
	void ApplyUserVideoSettings();

	const ADungeonLevelActor* GetDungeon() const { return Dungeon; }
	const TArray<TObjectPtr<AGrimVaultEnemy>>& GetEnemies() const { return SpawnedEnemies; }

	/** Enemy class spawned at each monster_pack marker (a pack of PackSizeMin..PackSizeMax). */
	UPROPERTY(EditDefaultsOnly, Category = "Enemies")
	TSubclassOf<AGrimVaultEnemy> DefaultEnemyClass;

	/** Enemies per monster_pack marker. */
	UPROPERTY(EditDefaultsOnly, Category = "Enemies", meta = (ClampMin = "1"))
	int32 PackSizeMin = 3;

	UPROPERTY(EditDefaultsOnly, Category = "Enemies", meta = (ClampMin = "1"))
	int32 PackSizeMax = 5;

	/** How far (uu) from the marker pack members are scattered. */
	UPROPERTY(EditDefaultsOnly, Category = "Enemies", meta = (ClampMin = "0.0"))
	float PackRadius = 350.0f;

	/** Pack members closer than this (uu) to each other are re-rolled. */
	UPROPERTY(EditDefaultsOnly, Category = "Enemies", meta = (ClampMin = "0.0"))
	float PackMinSpacing = 150.0f;

	/** Difficulty of this level's enemies: multipliers on max health and on the damage they deal. */
	UPROPERTY(EditDefaultsOnly, Category = "Enemies", meta = (ClampMin = "0.05"))
	float EnemyHealthScale = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Enemies", meta = (ClampMin = "0.0"))
	float EnemyDamageScale = 0.5f;

	/** Orbs scattered on random floor when the level is built (health and mana alternate). */
	UPROPERTY(EditDefaultsOnly, Category = "Orbs", meta = (ClampMin = "0"))
	int32 InitialOrbCount = 6;

	/** Cells around the player start where no orb is placed. */
	UPROPERTY(EditDefaultsOnly, Category = "Orbs", meta = (ClampMin = "0"))
	int32 OrbStartExclusionCells = 4;

	/** Chance that a dying enemy drops an orb, and how likely that orb is red (else blue). */
	UPROPERTY(EditDefaultsOnly, Category = "Orbs", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float OrbDropChance = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "Orbs", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float OrbDropHealthShare = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "Orbs", meta = (ClampMin = "1.0"))
	float OrbAmount = 30.0f;

	/** Maybe spawns an orb where an enemy died (called by AGrimVaultEnemy::Die). */
	void TrySpawnOrbDrop(const FVector& Location);

	/** The template used, relative to the project folder. */
	UPROPERTY(EditDefaultsOnly, Category = "Dungeon")
	FString LevelPath = TEXT("Content/Dungeon/Data/grimvault-01.level.json");

	UPROPERTY(EditDefaultsOnly, Category = "Dungeon")
	FString MappingPath = TEXT("Content/Dungeon/Data/mapping.json");

	UPROPERTY(EditDefaultsOnly, Category = "Dungeon")
	float CellSize = 200.0f;

	/** How far past the up stairs' footprint the start cell's centre must be (about a player radius). */
	UPROPERTY(EditDefaultsOnly, Category = "Dungeon")
	float FootClearance = 50.0f;

	/** How far (uu) from the start the player_start floor decal may move to find a spot that walls and stairs do not cover. */
	UPROPERTY(EditDefaultsOnly, Category = "Dungeon")
	float StartDecalSearch = 700.0f;

	/** Point of the decal picture (0..1, top left = 0, 0) the start should be closest to: just below the writing. */
	UPROPERTY(EditDefaultsOnly, Category = "Dungeon")
	FVector2D StartDecalAnchor = FVector2D(0.5, 0.75);

	/** Volume multiplier for the cathedral background music loop. */
	UPROPERTY(EditDefaultsOnly, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MusicVolume = 0.75f;

protected:
	virtual void BeginPlay() override;

private:
	void SpawnLighting();
	/** Sets the sun and sky light (spawned or placed in the map) to the dark dungeon values. */
	void ApplyLighting();
	/** Where the pawn should stand: the player_start cell, or the grid centre if there is none. */
	FVector GetStartLocation() const;
	/** Spawns a pack of enemies around each monster_pack marker on the current dungeon level. */
	void SpawnEnemies();
	/** Scatters InitialOrbCount health/mana orbs on random walkable cells away from the start. */
	void SpawnOrbs();
	void SpawnOrb(const FVector& Location, bool bHealth);
	void ClearOrbs();
	/** Destroys all spawned enemies before a dungeon rebuild. */
	void ClearEnemies();
	/**
	 * Moves the dungeon's player_start decal near the start, to the spot where most of it is seen: on walkable floor,
	 * outside stairs, not hidden by the hero standing at the start, and with nothing (walls, stairs, doors) between it
	 * and the play camera. Among equally visible
	 * spots, the one whose StartDecalAnchor is closest to the start wins.
	 */
	void PlaceStartDecal(const FVector& StartLocation) const;

	UPROPERTY()
	TObjectPtr<ADungeonLevelActor> Dungeon;

	UPROPERTY()
	TObjectPtr<APlayerStart> Start;

	/** The unbound volume ApplyLighting writes to. */
	UPROPERTY(Transient)
	TObjectPtr<APostProcessVolume> LightingVolume;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AGrimVaultEnemy>> SpawnedEnemies;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> DungeonAmbienceAudio;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> CathedralMusicAudio;
};
