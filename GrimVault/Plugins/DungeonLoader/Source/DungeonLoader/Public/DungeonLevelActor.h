#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonLevelActor.generated.h"

class UDecalComponent;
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
 * A thin-wall entry may add "decals": a deferred-decal material whose sheet holds a grid of frames
 * (as made by GrimVault's ue_build_decal.py), placed on some straight wall faces that look onto walkable cells:
 *   "decals": { "material": "/Game/.../MI_Cathedral_WallSymbols.MI_Cathedral_WallSymbols", "frames": 9,
 *               "chance": 0.1, "size": [90, 140], "height": [100, 150], "spacing": 4, "clear": 2, "seed": 1 }
 * See FWallDecals for the fields. The choice is random but fixed for a level and seed.
 * A marker entry (player_start included) may add "decal": one deferred decal (single-frame material)
 * projected on the floor, centred on the marker's cell, e.g. writing on the floor at the start:
 *   "player_start": { "decal": { "material": "/Game/.../MI_Cathedral_FloorBlood.MI_Cathedral_FloorBlood",
 *                                "size": [900, 900], "yaw": 45 } }
 * See FFloorDecal for the fields. An entry with "decal" needs no "mesh".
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

	/** World-space centres (floor height) of all markers with the given kind (e.g. "monster_pack"), as of the last Rebuild. */
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	TArray<FVector> GetMarkerLocations(FName Kind) const;

	/** The player_start "decal" from the last Rebuild, or null. The game may move it, e.g. to where it really spawns the player. */
	UFUNCTION(BlueprintPure, Category = "Dungeon")
	UDecalComponent* GetPlayerStartDecal() const { return PlayerStartDecal; }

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

	/** "decals" mapping option of a thin wall: symbols, stains... projected on its faces. */
	struct FWallDecals
	{
		FString MaterialPath;
		/** Frames in the material's sheet; each decal sets the material's "Frame" to one of 0..Frames-1. */
		int32 Frames = 1;
		/** Chance that an eligible face gets a decal. */
		float Chance = 0.1f;
		/** Decal width and height range (uu), picked per decal; capped at the cell size. */
		FVector2D Size = FVector2D(90.0, 140.0);
		/** Range of the decal centre's height above the floor (uu). */
		FVector2D Height = FVector2D(100.0, 150.0);
		/** Minimum distance in cells (Chebyshev) between two decals. */
		int32 Spacing = 4;
		/** Distance in cells (Chebyshev) kept free around tiles with "as" (torches, stairs). */
		int32 Clear = 2;
		int32 Seed = 1;
	};

	/** "decal" mapping option of a marker: one decal on the floor under it. */
	struct FFloorDecal
	{
		FString MaterialPath;
		/** Width and height (uu) of the picture on the floor. */
		FVector2D Size = FVector2D(400.0, 400.0);
		/** World yaw (degrees) the top of the picture faces; the game camera looks along yaw 45. */
		double Yaw = 45.0;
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
		TOptional<FWallDecals> Decals;
		TOptional<FFloorDecal> Decal;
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
	/**
	 * Decals of every thin-wall entry with "decals". Eligible faces are the full-length ones: the wall
	 * cell continues on both sides along the face and the cell in front is walkable. The decal's X axis
	 * points into the wall and its Y axis down, so the sheet shows upright (decal U runs along local Z, V along Y).
	 * Features are the tiles with "as" (cell index), kept clear by "clear".
	 */
	void AddWallDecals(const TMap<FString, FMeshEntry>& Mapping, const TArray<TPair<int32, const FMeshEntry*>>& Features);
	/** The entry's "decal" on the floor, centred at Location (actor space). Null when the material is missing. */
	UDecalComponent* AddFloorDecal(const FString& Name, const FFloorDecal& Decal, const FVector& Location);

	/** Tile names from the last Rebuild, row-major, with "as" applied. */
	TArray<FName> Tiles;

	/** Keyed by mapping name, so two names sharing a mesh can have different colours. */
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> MeshComponents;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UStaticMesh>> LoadedMeshes;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UClass>> LoadedActorClasses;

	UPROPERTY(Transient)
	TObjectPtr<UDecalComponent> PlayerStartDecal;

	FVector PlayerStartLocation = FVector::ZeroVector;
	bool bHasPlayerStart = false;
	TMultiMap<FName, FVector> MarkerLocations;
	FIntPoint GridSize = FIntPoint::ZeroValue;
	int32 BuildVersion = 0;
};
