// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultDoor.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultAudio.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** /Engine/BasicShapes/Cube is 100 uu on each side, centred on its pivot. */
	constexpr float CubeSize = 100.0f;
	/** The lintel rises this far above the wall top and overhangs the jambs and wall faces. */
	constexpr float LintelHeight = 60.0f;
	constexpr float LintelOverhang = 20.0f;
	constexpr float LintelDepthOverhang = 6.0f;
	/** Keeps the leaves off the floor and clear of the lintel. */
	constexpr float LeafGap = 2.0f;

	UStaticMeshComponent* CreatePiece(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		UStaticMeshComponent* Piece = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Piece->SetupAttachment(Parent);
		Piece->SetStaticMesh(Mesh);
		Piece->SetMaterial(0, Material);
		return Piece;
	}

	void PlaceBox(UStaticMeshComponent* Piece, const FVector& Centre, const FVector& Size)
	{
		Piece->SetRelativeLocation(Centre);
		Piece->SetRelativeScale3D(Size / CubeSize);
	}
}

AGrimVaultDoor::AGrimVaultDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	// Jambs use the wall material, which maps by world position, so their stone courses run on from the walls.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> WallMaterial(TEXT("/Game/Dungeon/Cathedral/Wall/Materials/MI_Cathedral_Wall_Plain.MI_Cathedral_Wall_Plain"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LintelMaterial(TEXT("/Game/Dungeon/Cathedral/Door/Materials/MI_Cathedral_Door_Lintel.MI_Cathedral_Door_Lintel"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LeftMaterial(TEXT("/Game/Dungeon/Cathedral/Door/Materials/MI_Cathedral_Door_LeafLeft.MI_Cathedral_Door_LeafLeft"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> RightMaterial(TEXT("/Game/Dungeon/Cathedral/Door/Materials/MI_Cathedral_Door_LeafRight.MI_Cathedral_Door_LeafRight"));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	JambLeft = CreatePiece(this, RootComponent, TEXT("JambLeft"), Cube.Object, WallMaterial.Object);
	JambRight = CreatePiece(this, RootComponent, TEXT("JambRight"), Cube.Object, WallMaterial.Object);
	Lintel = CreatePiece(this, RootComponent, TEXT("Lintel"), Cube.Object, LintelMaterial.Object);
	Lintel->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	HingeLeft = CreateDefaultSubobject<USceneComponent>(TEXT("HingeLeft"));
	HingeLeft->SetupAttachment(RootComponent);
	HingeRight = CreateDefaultSubobject<USceneComponent>(TEXT("HingeRight"));
	HingeRight->SetupAttachment(RootComponent);
	// The trigger opens the leaves before anyone reaches them, so they never need to block.
	LeafLeft = CreatePiece(this, HingeLeft, TEXT("LeafLeft"), Cube.Object, LeftMaterial.Object);
	LeafLeft->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LeafRight = CreatePiece(this, HingeRight, TEXT("LeafRight"), Cube.Object, RightMaterial.Object);
	LeafRight->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(RootComponent);
	Trigger->SetCollisionProfileName(TEXT("Trigger"));
	Trigger->SetGenerateOverlapEvents(true);

	Layout();
}

void AGrimVaultDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Layout();
}

void AGrimVaultDoor::BeginPlay()
{
	Super::BeginPlay();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AGrimVaultDoor::OnTriggerBegin);
	Trigger->OnComponentEndOverlap.AddDynamic(this, &AGrimVaultDoor::OnTriggerEnd);

	// A pawn already standing in the doorway (e.g. spawned there) gets no begin-overlap event.
	TArray<AActor*> Pawns;
	Trigger->GetOverlappingActors(Pawns, APawn::StaticClass());
	if (!Pawns.IsEmpty())
	{
		OnTriggerBegin(Trigger, Pawns[0], nullptr, 0, false, FHitResult());
	}
}

void AGrimVaultDoor::Layout()
{
	const float HalfOpening = OpeningWidth * 0.5f;
	const float JambWidth = FMath::Max(FrameWidth * 0.5f - HalfOpening, 1.0f);
	const float JambCentre = HalfOpening + JambWidth * 0.5f;
	PlaceBox(JambLeft, FVector(-JambCentre, 0.0f, WallHeight * 0.5f), FVector(JambWidth, WallThickness, WallHeight));
	PlaceBox(JambRight, FVector(JambCentre, 0.0f, WallHeight * 0.5f), FVector(JambWidth, WallThickness, WallHeight));

	// From the top of the opening to a little above the wall, so it reads as a crown from above.
	const float LintelTop = FMath::Max(WallHeight + 10.0f, OpeningHeight + LintelHeight);
	PlaceBox(Lintel, FVector(0.0f, 0.0f, (OpeningHeight + LintelTop) * 0.5f),
		FVector(OpeningWidth + 2.0f * LintelOverhang, WallThickness + 2.0f * LintelDepthOverhang, LintelTop - OpeningHeight));

	const float LeafWidth = HalfOpening - LeafGap;
	const float LeafHeight = OpeningHeight - 2.0f * LeafGap;
	HingeLeft->SetRelativeLocation(FVector(-HalfOpening, 0.0f, 0.0f));
	HingeRight->SetRelativeLocation(FVector(HalfOpening, 0.0f, 0.0f));
	PlaceBox(LeafLeft, FVector(LeafWidth * 0.5f, 0.0f, LeafGap + LeafHeight * 0.5f), FVector(LeafWidth, LeafThickness, LeafHeight));
	PlaceBox(LeafRight, FVector(-LeafWidth * 0.5f, 0.0f, LeafGap + LeafHeight * 0.5f), FVector(LeafWidth, LeafThickness, LeafHeight));

	Trigger->SetRelativeLocation(FVector(0.0f, 0.0f, WallHeight * 0.5f));
	Trigger->SetBoxExtent(FVector(HalfOpening, TriggerReach, WallHeight * 0.5f));

	ApplyOpenAmount();
}

void AGrimVaultDoor::OnTriggerBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!Cast<APawn>(OtherActor))
	{
		return;
	}
	// Swing away from whoever opens a closed door; a door already moving keeps its direction.
	if (OpenAmount <= 0.0f)
	{
		const float Side = GetActorTransform().InverseTransformPosition(OtherActor->GetActorLocation()).Y;
		SwingSign = Side >= 0.0f ? -1.0f : 1.0f;
	}
	SetTarget(1.0f);
}

void AGrimVaultDoor::OnTriggerEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	TArray<AActor*> Pawns;
	Trigger->GetOverlappingActors(Pawns, APawn::StaticClass());
	Pawns.Remove(OtherActor);
	if (Pawns.IsEmpty())
	{
		SetTarget(0.0f);
	}
}

void AGrimVaultDoor::SetTarget(float NewTarget)
{
	const float PreviousTarget = TargetAmount;
	TargetAmount = NewTarget;
	const bool bNeedMove = !FMath::IsNearlyEqual(OpenAmount, TargetAmount);
	SetActorTickEnabled(bNeedMove);

	if (bNeedMove && !FMath::IsNearlyEqual(PreviousTarget, NewTarget))
	{
		if (const UWorld* World = GetWorld(); World && World->IsGameWorld() && World->GetTimeSeconds() >= 0.25)
		{
			const EGrimVaultSound Sound = NewTarget > PreviousTarget ? EGrimVaultSound::EnvDoorOpen : EGrimVaultSound::EnvDoorClose;
			GrimVaultAudio::PlayAtLocation(this, Sound, GetActorLocation() + FVector(0.0, 0.0, 150.0),
				EGrimVaultAttenuation::Combat, 0.78f, 0.94f, 1.06f);
		}
	}
}

void AGrimVaultDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Speed = 1.0f / (TargetAmount > OpenAmount ? OpenTime : CloseTime);
	OpenAmount = FMath::FInterpConstantTo(OpenAmount, TargetAmount, DeltaSeconds, Speed);
	ApplyOpenAmount();
	if (FMath::IsNearlyEqual(OpenAmount, TargetAmount))
	{
		SetActorTickEnabled(false);
	}
}

void AGrimVaultDoor::ApplyOpenAmount()
{
	// Yaw turns +X towards +Y: the left leaf (pointing +X from its hinge) swings to SwingSign * Y
	// with a positive yaw, the right leaf (pointing -X) with a negative one.
	const float Angle = OpenAngle * FMath::SmoothStep(0.0f, 1.0f, OpenAmount) * SwingSign;
	HingeLeft->SetRelativeRotation(FRotator(0.0f, Angle, 0.0f));
	HingeRight->SetRelativeRotation(FRotator(0.0f, -Angle, 0.0f));
}

FBox AGrimVaultDoor::GetDoorwayBox() const
{
	const FBox LocalBox(
		FVector(-OpeningWidth * 0.5f, -30.0f, 0.0f),
		FVector(OpeningWidth * 0.5f, 30.0f, OpeningHeight));
	return LocalBox.TransformBy(GetActorTransform());
}
