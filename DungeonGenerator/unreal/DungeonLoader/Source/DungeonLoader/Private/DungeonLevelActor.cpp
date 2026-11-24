#include "DungeonLevelActor.h"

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
	GridSize = FIntPoint::ZeroValue;
	Tiles.Empty();

	TSharedPtr<FJsonObject> Level;
	TSharedPtr<FJsonObject> MappingJson;
	if (!ReadJsonFile(ResolveProjectPath(LevelPath), Level) ||
		!ReadJsonFile(ResolveProjectPath(MappingPath), MappingJson))
	{
		return;
	}

	// Name -> mesh entry. A value is an asset path string, or an object with "mesh" (or "as") and optional extras.
	TMap<FString, FMeshEntry> Mapping;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : MappingJson->Values)
	{
		if (!Pair.Value.IsValid())
		{
			continue;
		}
		FMeshEntry Entry;
		const TSharedPtr<FJsonObject>* Object = nullptr;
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
			Mapping.Add(Pair.Key, Entry);
		}
		else
		{
			UE_LOG(LogDungeonLoader, Warning, TEXT("Mapping \"%s\" is neither an asset path nor an object with \"mesh\" or \"as\""), *Pair.Key);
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

			if (Kind == TEXT("player_start"))
			{
				PlayerStartLocation = GetActorTransform().TransformPosition(Location);
				bHasPlayerStart = true;
				continue;
			}
			if (const FMeshEntry* Entry = Mapping.Find(Kind))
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
	// instance components are still attached. Remove every instanced mesh component.
	const TArray<UActorComponent*> Existing = GetInstanceComponents();
	for (UActorComponent* Component : Existing)
	{
		if (UInstancedStaticMeshComponent* Mesh = Cast<UInstancedStaticMeshComponent>(Component))
		{
			RemoveInstanceComponent(Mesh);
			Mesh->DestroyComponent();
		}
	}
	MeshComponents.Empty();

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
