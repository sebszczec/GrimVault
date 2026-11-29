#include "DungeonLevelActor.h"

#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogDungeonLoader, Log, All);

namespace
{
	FString ResolveProjectPath(const FString& Path)
	{
		return FPaths::IsRelative(Path) ? FPaths::Combine(FPaths::ProjectDir(), Path) : Path;
	}

	bool ReadJsonFile(const FString& Path, TSharedPtr<FJsonObject>& OutObject)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			UE_LOG(LogDungeonLoader, Error, TEXT("Could not read %s"), *Path);
			return false;
		}
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, OutObject) || !OutObject.IsValid())
		{
			UE_LOG(LogDungeonLoader, Error, TEXT("Invalid JSON in %s"), *Path);
			return false;
		}
		return true;
	}

	/** Reads a [x, y, z] array field. Returns false when the field is missing or malformed. */
	bool TryGetVector(const FJsonObject& Object, const TCHAR* Field, FVector& OutVector)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object.TryGetArrayField(Field, Values) || Values->Num() != 3)
		{
			return false;
		}
		double Components[3];
		for (int32 Index = 0; Index < 3; ++Index)
		{
			if (!(*Values)[Index].IsValid() || !(*Values)[Index]->TryGetNumber(Components[Index]))
			{
				return false;
			}
		}
		OutVector = FVector(Components[0], Components[1], Components[2]);
		return true;
	}

	/** Reads a [min, max] array field. Returns false when the field is missing or malformed. */
	bool TryGetRange(const FJsonObject& Object, const TCHAR* Field, FVector2D& OutRange)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		double Min = 0.0;
		double Max = 0.0;
		if (!Object.TryGetArrayField(Field, Values) || Values->Num() != 2 ||
			!(*Values)[0].IsValid() || !(*Values)[0]->TryGetNumber(Min) ||
			!(*Values)[1].IsValid() || !(*Values)[1]->TryGetNumber(Max))
		{
			return false;
		}
		OutRange = FVector2D(FMath::Min(Min, Max), FMath::Max(Min, Max));
		return true;
	}
}

ADungeonLevelActor::ADungeonLevelActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADungeonLevelActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();

	// Tiles is not saved, so it is empty until the first Rebuild in this world. Game worlds are
	// rebuilt by the game mode. Spawning actors while the level is still loading is unsafe, so wait a tick.
	UWorld* World = GetWorld();
	if (Tiles.IsEmpty() && World && World->WorldType == EWorldType::Editor)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
		{
			if (Tiles.IsEmpty() && IsValid(this) && GetWorld())
			{
				Rebuild();
			}
			return false;
		}));
	}
}

void ADungeonLevelActor::Rebuild()
{
	++BuildVersion;
	ClearComponents();
	bHasPlayerStart = false;
	MarkerLocations.Reset();
	GridSize = FIntPoint::ZeroValue;
	Tiles.Empty();

	TSharedPtr<FJsonObject> Level;
	TSharedPtr<FJsonObject> MappingJson;
	if (!ReadJsonFile(ResolveProjectPath(LevelPath), Level) ||
		!ReadJsonFile(ResolveProjectPath(MappingPath), MappingJson))
	{
		return;
	}

	// Name -> mesh entry. A value is an asset path string, or an object with "mesh" (or "as", or "decal") and optional extras.
	TMap<FString, FMeshEntry> Mapping;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : MappingJson->Values)
	{
		if (!Pair.Value.IsValid())
		{
			continue;
		}
		FMeshEntry Entry;
		const TSharedPtr<FJsonObject>* Object = nullptr;
		const TSharedPtr<FJsonObject>* DecalObject = nullptr;
		if (Pair.Value->TryGetObject(Object) && (*Object)->TryGetObjectField(TEXT("decal"), DecalObject))
		{
			FFloorDecal Decal;
			if ((*DecalObject)->TryGetStringField(TEXT("material"), Decal.MaterialPath))
			{
				// [width, height]; not TryGetRange, which sorts the pair.
				const TArray<TSharedPtr<FJsonValue>>* SizeValues = nullptr;
				double SizeX = 0.0;
				double SizeY = 0.0;
				if ((*DecalObject)->TryGetArrayField(TEXT("size"), SizeValues) && SizeValues->Num() == 2 &&
					(*SizeValues)[0].IsValid() && (*SizeValues)[0]->TryGetNumber(SizeX) &&
					(*SizeValues)[1].IsValid() && (*SizeValues)[1]->TryGetNumber(SizeY))
				{
					Decal.Size = FVector2D(SizeX, SizeY);
				}
				(*DecalObject)->TryGetNumberField(TEXT("yaw"), Decal.Yaw);
				Entry.Decal = Decal;
			}
			else
			{
				UE_LOG(LogDungeonLoader, Warning, TEXT("Mapping \"%s\" decal needs a \"material\"; ignoring it"), *Pair.Key);
			}
		}
		if (Pair.Value->TryGetString(Entry.MeshPath))
		{
			Mapping.Add(Pair.Key, Entry);
		}
		else if (Pair.Value->TryGetObject(Object) && (*Object)->TryGetStringField(TEXT("as"), Entry.As))
		{
			// Built as another entry; only the actor is its own.
			(*Object)->TryGetStringField(TEXT("actor"), Entry.ActorClass);
			Mapping.Add(Pair.Key, Entry);
		}
		else if (Pair.Value->TryGetObject(Object) && (*Object)->TryGetStringField(TEXT("mesh"), Entry.MeshPath))
		{
			TryGetVector(**Object, TEXT("scale"), Entry.Scale);
			TryGetVector(**Object, TEXT("offset"), Entry.Offset);
			(*Object)->TryGetStringField(TEXT("material"), Entry.MaterialPath);
			(*Object)->TryGetStringField(TEXT("actor"), Entry.ActorClass);
			FVector Color;
			if (TryGetVector(**Object, TEXT("color"), Color))
			{
				Entry.Color = FLinearColor(Color.X, Color.Y, Color.Z);
			}
			const TSharedPtr<FJsonObject>* ThinObject = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("thin"), ThinObject))
			{
				FThinWall Thin;
				double Thickness = 0.0;
				double Height = 0.0;
				if ((*ThinObject)->TryGetNumberField(TEXT("thickness"), Thickness) && Thickness > 0.0 &&
					(*ThinObject)->TryGetNumberField(TEXT("height"), Height) && Height > 0.0)
				{
					Thin.Thickness = Thickness;
					Thin.Height = Height;
					(*ThinObject)->TryGetStringField(TEXT("fill"), Thin.Fill);
					(*ThinObject)->TryGetBoolField(TEXT("solid"), Thin.bSolid);
					Entry.Thin = Thin;
				}
				else
				{
					UE_LOG(LogDungeonLoader, Warning, TEXT("Mapping \"%s\" thin needs positive \"thickness\" and \"height\"; drawing whole cells"), *Pair.Key);
				}
			}
			const TSharedPtr<FJsonObject>* DecalsObject = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("decals"), DecalsObject))
			{
				FWallDecals Decals;
				if (!Entry.Thin.IsSet() || !(*DecalsObject)->TryGetStringField(TEXT("material"), Decals.MaterialPath))
				{
					UE_LOG(LogDungeonLoader, Warning, TEXT("Mapping \"%s\" decals need \"thin\" and a \"material\"; ignoring them"), *Pair.Key);
				}
				else
				{
					(*DecalsObject)->TryGetNumberField(TEXT("frames"), Decals.Frames);
					(*DecalsObject)->TryGetNumberField(TEXT("chance"), Decals.Chance);
					TryGetRange(**DecalsObject, TEXT("size"), Decals.Size);
					TryGetRange(**DecalsObject, TEXT("height"), Decals.Height);
					(*DecalsObject)->TryGetNumberField(TEXT("spacing"), Decals.Spacing);
					(*DecalsObject)->TryGetNumberField(TEXT("clear"), Decals.Clear);
					(*DecalsObject)->TryGetNumberField(TEXT("seed"), Decals.Seed);
					Decals.Frames = FMath::Max(Decals.Frames, 1);
					Entry.Decals = Decals;
				}
			}
			Mapping.Add(Pair.Key, Entry);
		}
		else if (Entry.Decal.IsSet())
		{
			// A marker drawn only as a floor decal.
			Mapping.Add(Pair.Key, Entry);
		}
		else
		{
			UE_LOG(LogDungeonLoader, Warning, TEXT("Mapping \"%s\" is neither an asset path nor an object with \"mesh\", \"as\" or \"decal\""), *Pair.Key);
		}
	}
	for (TPair<FString, FMeshEntry>& Pair : Mapping)
	{
		const FMeshEntry* Target = Pair.Value.As.IsEmpty() ? nullptr : Mapping.Find(Pair.Value.As);
		if (!Pair.Value.As.IsEmpty() && (!Target || !Target->As.IsEmpty()))
		{
			UE_LOG(LogDungeonLoader, Warning, TEXT("Mapping \"%s\" \"as\" names \"%s\", which must be a mapping entry without \"as\"; ignoring \"as\""),
				*Pair.Key, *Pair.Value.As);
			Pair.Value.As.Empty();
		}
	}

	const int32 Width = Level->GetIntegerField(TEXT("width"));
	const TArray<TSharedPtr<FJsonValue>>* TileValues = nullptr;
	if (Width <= 0 || !Level->TryGetArrayField(TEXT("tiles"), TileValues))
	{
		UE_LOG(LogDungeonLoader, Error, TEXT("Level %s has no valid width or tiles"), *LevelPath);
		return;
	}
	GridSize = FIntPoint(Width, TileValues->Num() / Width);

	// Read the whole grid first: thin walls look at their neighbours. A tile whose entry has "as"
	// is stored under that name, so it is built like it; its own entry only adds the actor (below).
	Tiles.Init(NAME_None, GridSize.X * GridSize.Y);
	TArray<TPair<int32, const FMeshEntry*>> Features;
	for (int32 Index = 0; Index < Tiles.Num(); ++Index)
	{
		FString TileName;
		if (!(*TileValues)[Index]->TryGetString(TileName))
		{
			TileName = TEXT("void");
		}
		const FMeshEntry* Entry = Mapping.Find(TileName);
		if (Entry && !Entry->As.IsEmpty())
		{
			Features.Emplace(Index, Entry);
			TileName = Entry->As;
		}
		Tiles[Index] = FName(*TileName);
	}

	for (int32 Index = 0; Index < Tiles.Num(); ++Index)
	{
		const FString TileName = Tiles[Index].ToString();
		if (TileName == TEXT("void"))
		{
			continue;
		}
		if (const FMeshEntry* Entry = Mapping.Find(TileName))
		{
			const int32 X = Index % Width;
			const int32 Y = Index / Width;
			if (Entry->Thin.IsSet())
			{
				AddThinWall(X, Y, TileName, *Entry, Mapping);
			}
			else
			{
				AddInstance(TileName, *Entry, FVector(X * CellSize, Y * CellSize, 0.0f));
			}
			if (!Entry->ActorClass.IsEmpty())
			{
				SpawnTileActor(X, Y, *Entry);
			}
		}
	}

	for (const TPair<int32, const FMeshEntry*>& Feature : Features)
	{
		if (!Feature.Value->ActorClass.IsEmpty())
		{
			SpawnTileActor(Feature.Key % Width, Feature.Key / Width, *Feature.Value);
		}
	}

	AddEnclosedFill(Mapping);
	AddWallDecals(Mapping, Features);

	const TArray<TSharedPtr<FJsonValue>>* Markers = nullptr;
	if (Level->TryGetArrayField(TEXT("markers"), Markers))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Markers)
		{
			const TSharedPtr<FJsonObject>* Marker = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Marker))
			{
				continue;
			}
			const FString Kind = (*Marker)->GetStringField(TEXT("kind"));
			// Markers sit in the centre of their cell, in actor space.
			const FVector Location(((*Marker)->GetIntegerField(TEXT("x")) + 0.5) * CellSize,
				((*Marker)->GetIntegerField(TEXT("y")) + 0.5) * CellSize, 0.0);
			const FVector WorldLocation = GetActorTransform().TransformPosition(Location);
			MarkerLocations.Add(FName(*Kind), WorldLocation);

			const FMeshEntry* Entry = Mapping.Find(Kind);
			UDecalComponent* Decal = Entry && Entry->Decal.IsSet() ? AddFloorDecal(Kind, Entry->Decal.GetValue(), Location) : nullptr;
			if (Kind == TEXT("player_start"))
			{
				PlayerStartDecal = Decal;
				PlayerStartLocation = WorldLocation;
				bHasPlayerStart = true;
				continue;
			}
			if (Entry && !Entry->MeshPath.IsEmpty())
			{
				AddInstance(Kind, *Entry, Location);
			}
		}
	}

	UE_LOG(LogDungeonLoader, Log, TEXT("Built %s from %s: %dx%d cells, %d mesh components"),
		*GetName(), *LevelPath, GridSize.X, GridSize.Y, MeshComponents.Num());
}

void ADungeonLevelActor::ClearComponents()
{
	// MeshComponents is transient, so after a map reload it is empty while the saved
	// instance components are still attached. Remove every instanced mesh and decal component.
	const TArray<UActorComponent*> Existing = GetInstanceComponents();
	for (UActorComponent* Component : Existing)
	{
		if (Component && (Component->IsA<UInstancedStaticMeshComponent>() || Component->IsA<UDecalComponent>()))
		{
			RemoveInstanceComponent(Component);
			Component->DestroyComponent();
		}
	}
	MeshComponents.Empty();
	PlayerStartDecal = nullptr;

	// Tile actors are transient: after a map reload they are gone, so destroying the attached
	// transient actors is enough to clear them in every case.
	TArray<AActor*> Attached;
	GetAttachedActors(Attached);
	for (AActor* Actor : Attached)
	{
		if (Actor && Actor->HasAnyFlags(RF_Transient))
		{
			Actor->Destroy();
		}
	}
}

UStaticMesh* ADungeonLevelActor::LoadMesh(const FString& AssetPath)
{
	if (const TObjectPtr<UStaticMesh>* Cached = LoadedMeshes.Find(AssetPath))
	{
		return Cached->Get();
	}
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *AssetPath);
	if (!Mesh)
	{
		UE_LOG(LogDungeonLoader, Warning, TEXT("Mesh not found: %s"), *AssetPath);
	}
	LoadedMeshes.Add(AssetPath, Mesh);
	return Mesh;
}

UInstancedStaticMeshComponent* ADungeonLevelActor::GetComponent(const FString& Name, const FMeshEntry& Entry)
{
	UInstancedStaticMeshComponent* Component = nullptr;
	if (const TObjectPtr<UInstancedStaticMeshComponent>* Existing = MeshComponents.Find(Name))
	{
		Component = Existing->Get();
	}
	else
	{
		UStaticMesh* Mesh = LoadMesh(Entry.MeshPath);
		if (!Mesh)
		{
			return nullptr;
		}
		// Rebuild destroys the old components, but their names stay taken until garbage collection.
		const FName ComponentName = MakeUniqueObjectName(this, UInstancedStaticMeshComponent::StaticClass(), FName(*FString::Printf(TEXT("ISM_%s"), *Name)));
		Component = NewObject<UInstancedStaticMeshComponent>(this, ComponentName);
		Component->SetStaticMesh(Mesh);
		if (!Entry.MaterialPath.IsEmpty())
		{
			if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *Entry.MaterialPath))
			{
				Component->SetMaterial(0, Material);
			}
			else
			{
				UE_LOG(LogDungeonLoader, Warning, TEXT("Material not found: %s"), *Entry.MaterialPath);
			}
		}
		if (Entry.Color.IsSet())
		{
			if (UMaterialInstanceDynamic* Material = Component->CreateDynamicMaterialInstance(0))
			{
				Material->SetVectorParameterValue(TEXT("Color"), Entry.Color.GetValue());
			}
		}
		Component->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepRelativeTransform);
		Component->RegisterComponent();
		AddInstanceComponent(Component);
		MeshComponents.Add(Name, Component);
	}
	return Component;
}

void ADungeonLevelActor::SpawnTileActor(int32 X, int32 Y, const FMeshEntry& Entry)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	TObjectPtr<UClass>* Class = LoadedActorClasses.Find(Entry.ActorClass);
	if (!Class)
	{
		Class = &LoadedActorClasses.Add(Entry.ActorClass, LoadClass<AActor>(nullptr, *Entry.ActorClass));
		if (!*Class)
		{
			UE_LOG(LogDungeonLoader, Warning, TEXT("Actor class not found: %s"), *Entry.ActorClass);
		}
	}
	if (!*Class)
	{
		return;
	}

	double Yaw = 0.0;
	if (Entry.As.IsEmpty())
	{
		const bool bBlockedAlongX = !IsWalkable(FIntPoint(X - 1, Y)) && !IsWalkable(FIntPoint(X + 1, Y));
		Yaw = bBlockedAlongX ? 0.0 : 90.0;
	}
	else
	{
		// Wall-mounted: face the first walkable side.
		const FIntPoint Directions[] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
		for (const FIntPoint& Direction : Directions)
		{
			if (IsWalkable(FIntPoint(X, Y) + Direction))
			{
				Yaw = FMath::RadiansToDegrees(FMath::Atan2(double(Direction.Y), double(Direction.X)));
				break;
			}
		}
	}
	const FTransform Local(FRotator(0.0, Yaw, 0.0), FVector((X + 0.5) * CellSize, (Y + 0.5) * CellSize, 0.0));
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AActor* Actor = World->SpawnActor<AActor>(Class->Get(), Local * GetActorTransform(), Params))
	{
		Actor->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	}
}

void ADungeonLevelActor::AddInstance(const FString& Name, const FMeshEntry& Entry, const FVector& Location)
{
	if (UInstancedStaticMeshComponent* Component = GetComponent(Name, Entry))
	{
		Component->AddInstance(FTransform(FRotator::ZeroRotator, Location + Entry.Offset, Entry.Scale));
	}
}

void ADungeonLevelActor::AddBox(const FString& Name, const FMeshEntry& Entry, const FVector& Centre, const FVector& Size)
{
	UInstancedStaticMeshComponent* Component = GetComponent(Name, Entry);
	if (!Component)
	{
		return;
	}
	// Scale the mesh's bounds to the box, then move the scaled bounds' centre onto Centre.
	const FBoxSphereBounds Bounds = Component->GetStaticMesh()->GetBounds();
	const FVector Extent = Bounds.BoxExtent.ComponentMax(FVector(UE_KINDA_SMALL_NUMBER));
	const FVector Scale = Size / (2.0 * Extent);
	Component->AddInstance(FTransform(FRotator::ZeroRotator, Centre - Bounds.Origin * Scale, Scale));
}

void ADungeonLevelActor::AddThinWall(int32 X, int32 Y, const FString& Name, const FMeshEntry& Entry, const TMap<FString, FMeshEntry>& Mapping)
{
	const FThinWall& Thin = Entry.Thin.GetValue();
	const FName Kind(*Name);
	const double Half = CellSize * 0.5;
	const FVector Centre((X + 0.5) * CellSize, (Y + 0.5) * CellSize, Thin.Height * 0.5);

	// Post in the middle, so a wall with no wall neighbours is still visible.
	AddBox(Name, Entry, Centre, FVector(Thin.Thickness, Thin.Thickness, Thin.Height));

	// Arms from the centre to the shared edge; the neighbour's arm continues from there.
	const FIntPoint Directions[] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
	for (const FIntPoint& Direction : Directions)
	{
		if (GetTileName(FIntPoint(X, Y) + Direction) != Kind)
		{
			continue;
		}
		const FVector Size = Direction.X != 0
			? FVector(Half, Thin.Thickness, Thin.Height)
			: FVector(Thin.Thickness, Half, Thin.Height);
		AddBox(Name, Entry, Centre + FVector(Direction.X * Half * 0.5, Direction.Y * Half * 0.5, 0.0), Size);
	}

	// Floor (or other fill) on each quarter that touches a walkable tile, using the fill
	// entry's own cell placement shrunk to the quarter.
	const FMeshEntry* Fill = Thin.Fill.IsEmpty() ? nullptr : Mapping.Find(Thin.Fill);
	if (!Fill)
	{
		return;
	}
	for (int32 QX = 0; QX < 2; ++QX)
	{
		for (int32 QY = 0; QY < 2; ++QY)
		{
			const int32 DX = QX ? 1 : -1;
			const int32 DY = QY ? 1 : -1;
			if (!IsWalkable(FIntPoint(X + DX, Y)) && !IsWalkable(FIntPoint(X, Y + DY)) && !IsWalkable(FIntPoint(X + DX, Y + DY)))
			{
				continue;
			}
			const FVector Location(X * CellSize + QX * Half + Fill->Offset.X * 0.5,
				Y * CellSize + QY * Half + Fill->Offset.Y * 0.5, Fill->Offset.Z);
			if (UInstancedStaticMeshComponent* Component = GetComponent(Thin.Fill, *Fill))
			{
				Component->AddInstance(FTransform(FRotator::ZeroRotator, Location,
					FVector(Fill->Scale.X * 0.5, Fill->Scale.Y * 0.5, Fill->Scale.Z)));
			}
		}
	}
}

void ADungeonLevelActor::AddWallDecals(const TMap<FString, FMeshEntry>& Mapping, const TArray<TPair<int32, const FMeshEntry*>>& Features)
{
	TArray<FIntPoint> FeatureCells;
	for (const TPair<int32, const FMeshEntry*>& Feature : Features)
	{
		FeatureCells.Add(FIntPoint(Feature.Key % GridSize.X, Feature.Key / GridSize.X));
	}
	auto Near = [](const TArray<FIntPoint>& Cells, FIntPoint Cell, int32 Distance)
	{
		return Cells.ContainsByPredicate([Cell, Distance](const FIntPoint& Other)
		{
			return FMath::Max(FMath::Abs(Other.X - Cell.X), FMath::Abs(Other.Y - Cell.Y)) <= Distance;
		});
	};

	for (const TPair<FString, FMeshEntry>& Pair : Mapping)
	{
		if (!Pair.Value.Decals.IsSet())
		{
			continue;
		}
		const FWallDecals& Decals = Pair.Value.Decals.GetValue();
		const FThinWall& Thin = Pair.Value.Thin.GetValue();
		UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *Decals.MaterialPath);
		if (!Material)
		{
			UE_LOG(LogDungeonLoader, Warning, TEXT("Decal material not found: %s"), *Decals.MaterialPath);
			continue;
		}

		const FName Kind(*Pair.Key);
		FRandomStream Random(Decals.Seed);
		TArray<FIntPoint> Placed;
		const FIntPoint Directions[] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
		for (int32 Y = 0; Y < GridSize.Y; ++Y)
		{
			for (int32 X = 0; X < GridSize.X; ++X)
			{
				const FIntPoint Cell(X, Y);
				if (GetTileName(Cell) != Kind)
				{
					continue;
				}
				for (const FIntPoint& Direction : Directions)
				{
					// Roll first, so one face's checks do not shift the dice for the others.
					const bool bRoll = Random.FRand() < Decals.Chance;
					const FIntPoint Along(Direction.Y, Direction.X);
					if (!bRoll || !IsWalkable(Cell + Direction) || GetTileName(Cell + Along) != Kind || GetTileName(Cell - Along) != Kind ||
						Near(FeatureCells, Cell, Decals.Clear) || Near(Placed, Cell, Decals.Spacing - 1))
					{
						continue;
					}
					Placed.Add(Cell);

					const double Size = FMath::Min(Random.FRandRange(Decals.Size.X, Decals.Size.Y), double(CellSize));
					const double Shift = (CellSize - Size) * 0.5 * Random.FRandRange(-1.0, 1.0);
					const double Height = FMath::Clamp(Random.FRandRange(Decals.Height.X, Decals.Height.Y), Size * 0.5 + 5.0, Thin.Height - Size * 0.5 - 5.0);
					const FVector Out(Direction.X, Direction.Y, 0.0);
					const FVector Side(Along.X, Along.Y, 0.0);
					const FVector Centre = FVector((X + 0.5) * CellSize, (Y + 0.5) * CellSize, Height) + Out * (Thin.Thickness * 0.5) + Side * Shift;
					// X into the wall; Z to the viewer's right (decal U); then Y points down (decal V). A small random tilt.
					const FVector Into = -Out;
					const FQuat Rotation = FRotationMatrix::MakeFromXZ(Into, FVector(-Into.Y, Into.X, 0.0)).ToQuat() *
						FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Random.FRandRange(-12.0, 12.0)));

					const FName ComponentName = MakeUniqueObjectName(this, UDecalComponent::StaticClass(), FName(*FString::Printf(TEXT("Decal_%s"), *Pair.Key)));
					UDecalComponent* Decal = NewObject<UDecalComponent>(this, ComponentName);
					Decal->SetDecalMaterial(Material);
					// Thin box: deep enough for the wall face only, so nothing walking past gets painted.
					Decal->DecalSize = FVector(12.0, Size * 0.5, Size * 0.5);
					// The camera is high up, so the default fade would hide them.
					Decal->SetFadeScreenSize(0.0f);
					Decal->SetRelativeTransform(FTransform(Rotation, Centre));
					Decal->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepRelativeTransform);
					Decal->RegisterComponent();
					AddInstanceComponent(Decal);
					if (UMaterialInstanceDynamic* Instance = Decal->CreateDynamicMaterialInstance())
					{
						Instance->SetScalarParameterValue(TEXT("Frame"), Random.RandRange(0, Decals.Frames - 1));
						Instance->SetScalarParameterValue(TEXT("Mirror"), Random.FRand() < 0.5f ? 1.0f : 0.0f);
						Instance->SetScalarParameterValue(TEXT("Opacity"), Random.FRandRange(0.55, 0.90));
						if (Random.FRand() < 0.18f)
						{
							Instance->SetScalarParameterValue(TEXT("EmissiveStrength"), Random.FRandRange(0.55f, 1.05f));
							Instance->SetScalarParameterValue(TEXT("EmissivePhase"), Random.FRandRange(0.0f, 6.283185f));
						}
						else
						{
							Instance->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.0f);
						}
					}
				}
			}
		}
		UE_LOG(LogDungeonLoader, Log, TEXT("Placed %d \"%s\" decals"), Placed.Num(), *Pair.Key);
	}
}

UDecalComponent* ADungeonLevelActor::AddFloorDecal(const FString& Name, const FFloorDecal& Decal, const FVector& Location)
{
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *Decal.MaterialPath);
	if (!Material)
	{
		UE_LOG(LogDungeonLoader, Warning, TEXT("Decal material not found: %s"), *Decal.MaterialPath);
		return nullptr;
	}
	// X down into the floor; Z to the right of someone facing Yaw (decal U), so Y points back towards them
	// (decal V) and the top of the picture faces Yaw.
	const double Yaw = FMath::DegreesToRadians(Decal.Yaw);
	const FVector Right(-FMath::Sin(Yaw), FMath::Cos(Yaw), 0.0);
	const FQuat Rotation = FRotationMatrix::MakeFromXZ(-FVector::ZAxisVector, Right).ToQuat();

	const FName ComponentName = MakeUniqueObjectName(this, UDecalComponent::StaticClass(), FName(*FString::Printf(TEXT("Decal_%s"), *Name)));
	UDecalComponent* Component = NewObject<UDecalComponent>(this, ComponentName);
	Component->SetDecalMaterial(Material);
	// Thin box around the floor surface, so wall bases and whoever stands on it are barely touched.
	Component->DecalSize = FVector(10.0, Decal.Size.Y * 0.5, Decal.Size.X * 0.5);
	Component->SetFadeScreenSize(0.0f);
	Component->SetRelativeTransform(FTransform(Rotation, Location));
	Component->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepRelativeTransform);
	Component->RegisterComponent();
	AddInstanceComponent(Component);
	return Component;
}

void ADungeonLevelActor::AddEnclosedFill(const TMap<FString, FMeshEntry>& Mapping)
{
	// Quarters outside a thin-wall cell use the first solid entry by name.
	FString DefaultName;
	for (const TPair<FString, FMeshEntry>& Pair : Mapping)
	{
		if (Pair.Value.Thin.IsSet() && Pair.Value.Thin->bSolid && (DefaultName.IsEmpty() || Pair.Key < DefaultName))
		{
			DefaultName = Pair.Key;
		}
	}
	if (DefaultName.IsEmpty())
	{
		return;
	}

	auto ThinAt = [this, &Mapping](FIntPoint Cell) -> const FMeshEntry*
	{
		const FMeshEntry* Entry = Mapping.Find(GetTileName(Cell).ToString());
		return Entry && Entry->Thin.IsSet() ? Entry : nullptr;
	};
	auto HasArm = [this, &ThinAt](FIntPoint Cell, FIntPoint Direction)
	{
		return ThinAt(Cell) && GetTileName(Cell + Direction) == GetTileName(Cell);
	};

	// Flood the half-cell grid from the map edge and from every quarter next to a walkable tile;
	// inside one cell, a wall arm between two quarters blocks the way. What stays unreached is enclosed.
	const int32 QW = GridSize.X * 2;
	const int32 QH = GridSize.Y * 2;
	TArray<bool> Reached;
	Reached.Init(false, QW * QH);
	TArray<FIntPoint> Stack;
	for (int32 QY = 0; QY < QH; ++QY)
	{
		for (int32 QX = 0; QX < QW; ++QX)
		{
			const FIntPoint Cell(QX / 2, QY / 2);
			const int32 SX = QX % 2 ? 1 : -1;
			const int32 SY = QY % 2 ? 1 : -1;
			const bool bOpen = IsWalkable(Cell) || IsWalkable(Cell + FIntPoint(SX, 0)) || IsWalkable(Cell + FIntPoint(0, SY)) || IsWalkable(Cell + FIntPoint(SX, SY));
			if (bOpen || QX == 0 || QY == 0 || QX == QW - 1 || QY == QH - 1)
			{
				Reached[QY * QW + QX] = true;
				Stack.Add(FIntPoint(QX, QY));
			}
		}
	}
	const FIntPoint Steps[] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
	while (Stack.Num() > 0)
	{
		const FIntPoint Q = Stack.Pop(EAllowShrinking::No);
		const FIntPoint Cell(Q.X / 2, Q.Y / 2);
		for (const FIntPoint& Step : Steps)
		{
			const FIntPoint N = Q + Step;
			if (N.X < 0 || N.Y < 0 || N.X >= QW || N.Y >= QH || Reached[N.Y * QW + N.X])
			{
				continue;
			}
			if (N.X / 2 == Cell.X && N.Y / 2 == Cell.Y)
			{
				const FIntPoint Arm = Step.X != 0 ? FIntPoint(0, Q.Y % 2 ? 1 : -1) : FIntPoint(Q.X % 2 ? 1 : -1, 0);
				if (HasArm(Cell, Arm))
				{
					continue;
				}
			}
			Reached[N.Y * QW + N.X] = true;
			Stack.Add(N);
		}
	}

	const double Half = CellSize * 0.5;
	for (int32 QY = 0; QY < QH; ++QY)
	{
		for (int32 QX = 0; QX < QW; ++QX)
		{
			if (Reached[QY * QW + QX])
			{
				continue;
			}
			const FIntPoint Cell(QX / 2, QY / 2);
			const FMeshEntry* Own = ThinAt(Cell);
			if (Own && !Own->Thin->bSolid)
			{
				continue;
			}
			const FString Name = Own ? GetTileName(Cell).ToString() : DefaultName;
			const FMeshEntry& Entry = Own ? *Own : Mapping[DefaultName];
			const float Height = Entry.Thin->Height;
			AddBox(Name, Entry, FVector(Cell.X * CellSize + (QX % 2 + 0.5) * Half, Cell.Y * CellSize + (QY % 2 + 0.5) * Half, Height * 0.5),
				FVector(Half, Half, Height));
		}
	}
}

FName ADungeonLevelActor::GetTileName(FIntPoint Cell) const
{
	if (Cell.X < 0 || Cell.Y < 0 || Cell.X >= GridSize.X || Cell.Y >= GridSize.Y || Tiles.Num() != GridSize.X * GridSize.Y)
	{
		return FName(TEXT("void"));
	}
	return Tiles[Cell.Y * GridSize.X + Cell.X];
}

bool ADungeonLevelActor::IsWalkable(FIntPoint Cell) const
{
	static const FName Walkable[] = { TEXT("floor"), TEXT("door"), TEXT("stairs_up"), TEXT("stairs_down") };
	const FName Tile = GetTileName(Cell);
	for (const FName& Name : Walkable)
	{
		if (Tile == Name)
		{
			return true;
		}
	}
	return false;
}

FIntPoint ADungeonLevelActor::WorldToCell(const FVector& WorldLocation) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldLocation);
	return FIntPoint(FMath::FloorToInt32(Local.X / CellSize), FMath::FloorToInt32(Local.Y / CellSize));
}

FVector ADungeonLevelActor::CellCentre(FIntPoint Cell) const
{
	return GetActorTransform().TransformPosition(FVector((Cell.X + 0.5) * CellSize, (Cell.Y + 0.5) * CellSize, 0.0));
}

TArray<FVector> ADungeonLevelActor::GetMarkerLocations(FName Kind) const
{
	TArray<FVector> OutLocations;
	MarkerLocations.MultiFind(Kind, OutLocations, true);
	return OutLocations;
}
