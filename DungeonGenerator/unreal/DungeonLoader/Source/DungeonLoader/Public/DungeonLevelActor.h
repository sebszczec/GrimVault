#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonLevelActor.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

/**
 * Builds a dungeon from a DungeonGenerator level template (.level.json).
 * Each mapping entry gets one instanced-mesh component, so large levels stay cheap to render.
 *
 * Tile and marker names are looked up in a mapping file. A value is either an asset path
 *   { "wall": "/Game/Dungeon/SM_Wall.SM_Wall" }
 * or an object with an optional scale, offset (Unreal units), material (replaces the mesh's
 * first material) and colour (linear RGB, set as the material's "Color" parameter, as on
 * /Engine/BasicShapes/BasicShapeMaterial)
 *   { "wall": { "mesh": "/Engine/BasicShapes/Cube.Cube", "scale": [2, 2, 3], "offset": [100, 100, 150],
 *               "material": "/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial", "color": [0.3, 0.3, 0.3] } }
 * An object may also name an actor class to spawn on each tile, turned to face the passage
 * (see SpawnTileActor), e.g. a door with moving parts: "actor": "/Script/GrimVault.GrimVaultDoor".
 * An object with "as" (another mapping name) instead of "mesh" builds the tile exactly as that name,
 * joined to its neighbours, and only adds its own actor, e.g. a wall with a torch:
 *   { "torch": { "as": "wall", "actor": "/Script/GrimVault.GrimVaultTorch" } }
 * GetTileName reports such a tile under the "as" name.
 * Names missing from the mapping are skipped. The same mapping file is used by
 * the Python importer in unreal/python.
 */
UCLASS(BlueprintType)
class DUNGEONLOADER_API ADungeonLevelActor : public AActor
{
	GENERATED_BODY()

public:
	ADungeonLevelActor();

	/** Path to a .level.json file. Relative paths are taken from the project folder. */
	UPROPERTY(EditAnywhere, Category = "Dungeon")
	FString LevelPath;

	/** Path to the name-to-mesh mapping JSON. Relative paths are taken from the project folder. */
	UPROPERTY(EditAnywhere, Category = "Dungeon")
	FString MappingPath;

	/** Unreal units per tile. */
	UPROPERTY(EditAnywhere, Category = "Dungeon", meta = (ClampMin = "1.0"))
	float CellSize = 200.0f;

	/** Rebuilds the level from the files above. Works in the editor and at runtime. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Dungeon")
	void Rebuild();

	/** World-space centre of the player_start cell, as of the last Rebuild. Only valid when HasPlayerStart() is true. */
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	FVector GetPlayerStartLocation() const { return PlayerStartLocation; }

	UFUNCTION(BlueprintPure, Category = "Dungeon")
	bool HasPlayerStart() const { return bHasPlayerStart; }

	/** Goes up by one on every Rebuild, so viewers of the grid (e.g. a minimap) can tell it changed. */
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	int32 GetBuildVersion() const { return BuildVersion; }

	/** Level size in cells, as of the last Rebuild. */
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	FIntPoint GetGridSize() const { return GridSize; }

	/** Tile name at a cell ("void" outside the grid), as of the last Rebuild. */
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	FName GetTileName(FIntPoint Cell) const;

	/** True for tiles a player can stand on: floor, door, stairs_up, stairs_down (as the template validator). */
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	bool IsWalkable(FIntPoint Cell) const;

	/** The cell containing a world position (may be outside the grid). */
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	FIntPoint WorldToCell(const FVector& WorldLocation) const;

	/** World-space centre of a cell, at floor height. */
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	FVector CellCentre(FIntPoint Cell) const;

protected:
	/** In editor worlds, rebuilds once after the map loads, so the transient tile actors (doors) show without clicking Rebuild. */
	virtual void PostRegisterAllComponents() override;

private:
	/** "thin" mapping option: the tile is drawn as a thin wall along the cell's centre lines. */
	struct FThinWall
	{
		float Thickness = 40.0f;
		float Height = 250.0f;
		/** Mapping name placed on the quarters of the cell that touch walkable tiles. Empty for none. */
		FString Fill;
		/** Also fill the areas the walls close off from the map edge and walkable tiles. */
		bool bSolid = false;
	};

	/** One mapping value: the mesh and how to place it relative to its cell point. */
	struct FMeshEntry
	{
		FString MeshPath;
		FVector Scale = FVector::OneVector;
		FVector Offset = FVector::ZeroVector;
		FString MaterialPath;
		TOptional<FLinearColor> Color;
		TOptional<FThinWall> Thin;
		/** Class path of an actor spawned on each tile. Empty for none. */
		FString ActorClass;
		/** "as": mapping name the tile is built as. Empty for none. */
		FString As;
	};

	void ClearComponents();
	UStaticMesh* LoadMesh(const FString& AssetPath);
	/** The instanced component for a mapping name, created on first use. Null when the mesh is missing. */
	UInstancedStaticMeshComponent* GetComponent(const FString& Name, const FMeshEntry& Entry);
	/** Adds one instance of the entry mapped from Name at Location (actor space). */
	void AddInstance(const FString& Name, const FMeshEntry& Entry, const FVector& Location);
	/** Adds one instance scaled so the mesh's bounds fill a box of Size centred at Centre (actor space). */
	void AddBox(const FString& Name, const FMeshEntry& Entry, const FVector& Centre, const FVector& Size);
	/** Post, arms and fill for one thin-wall cell. Same pieces as plan_thin_wall in unreal/python. */
	void AddThinWall(int32 X, int32 Y, const FString& Name, const FMeshEntry& Entry, const TMap<FString, FMeshEntry>& Mapping);
	/** Full-height blocks on the quarter cells that solid thin walls close off. Same pieces as plan_enclosed_fill in unreal/python. */
	void AddEnclosedFill(const TMap<FString, FMeshEntry>& Mapping);
	/**
	 * Spawns the entry's actor at the cell centre, attached to this actor. Its X axis runs along
	 * the blocked sides: yaw 0 when the cells at X-1 and X+1 are not walkable, else 90.
	 * For an entry with "as" (a wall-mounted feature) the X axis points at the walkable side instead.
	 * The actor is transient, so it is never saved with the map and Rebuild replaces it.
	 */
	void SpawnTileActor(int32 X, int32 Y, const FMeshEntry& Entry);

	/** Tile names from the last Rebuild, row-major, with "as" applied. */
	TArray<FName> Tiles;

	/** Keyed by mapping name, so two names sharing a mesh can have different colours. */
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> MeshComponents;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UStaticMesh>> LoadedMeshes;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UClass>> LoadedActorClasses;

	FVector PlayerStartLocation = FVector::ZeroVector;
	bool bHasPlayerStart = false;
	FIntPoint GridSize = FIntPoint::ZeroValue;
	int32 BuildVersion = 0;
};
