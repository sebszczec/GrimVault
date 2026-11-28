// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GrimVaultDoor.generated.h"

class UBoxComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;

/**
 * A double door spawned by ADungeonLevelActor on each "door" tile (mapping "actor" field).
 * Stone jambs fill the gap to the neighbouring wall posts, a carved lintel sits over the opening,
 * and two oak leaves swing away from the first pawn that steps into the trigger, then close once
 * no pawn is left in it. The actor's X axis runs along the wall line; the passage is along Y.
 * All pieces are scaled engine cubes, so the door needs no meshes of its own.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultDoor : public AActor
{
	GENERATED_BODY()

public:
	AGrimVaultDoor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	/** True when the door leaves are mostly closed (blocks AI line of sight). */
	bool IsClosed() const { return OpenAmount < 0.25f; }

	/** World-space bounding box of the closed doorway leaves (for AI line-of-sight checks). */
	FBox GetDoorwayBox() const;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnTriggerBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnTriggerEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	/** Places and sizes every piece from the properties below. */
	void Layout();
	void SetTarget(float NewTarget);
	void ApplyOpenAmount();

	/** Clear width between the jambs (two leaves of half this each); wider than the hero's 168 uu capsule. */
	UPROPERTY(EditAnywhere, Category = "Door", meta = (ClampMin = "20.0"))
	float OpeningWidth = 260.0f;

	/** Clear height under the lintel; above the 2x knight (about 380 uu). */
	UPROPERTY(EditAnywhere, Category = "Door", meta = (ClampMin = "20.0"))
	float OpeningHeight = 400.0f;

	/** Gap the jambs fill: between the neighbouring walls' centre posts (2 cells minus one wall thickness). */
	UPROPERTY(EditAnywhere, Category = "Door", meta = (ClampMin = "20.0"))
	float FrameWidth = 360.0f;

	UPROPERTY(EditAnywhere, Category = "Door", meta = (ClampMin = "1.0"))
	float WallHeight = 500.0f;

	UPROPERTY(EditAnywhere, Category = "Door", meta = (ClampMin = "1.0"))
	float WallThickness = 40.0f;

	UPROPERTY(EditAnywhere, Category = "Door", meta = (ClampMin = "1.0"))
	float LeafThickness = 10.0f;

	/** Leaf angle when fully open, in degrees. */
	UPROPERTY(EditAnywhere, Category = "Door", meta = (ClampMin = "0.0", ClampMax = "170.0"))
	float OpenAngle = 90.0f;

	UPROPERTY(EditAnywhere, Category = "Door", meta = (ClampMin = "0.01"))
	float OpenTime = 0.45f;

	UPROPERTY(EditAnywhere, Category = "Door", meta = (ClampMin = "0.01"))
	float CloseTime = 0.7f;

	/** How far the trigger reaches along the passage on each side of the door. */
	UPROPERTY(EditAnywhere, Category = "Door", meta = (ClampMin = "1.0"))
	float TriggerReach = 220.0f;

	UPROPERTY(VisibleAnywhere, Category = "Door")
	TObjectPtr<UStaticMeshComponent> JambLeft;

	UPROPERTY(VisibleAnywhere, Category = "Door")
	TObjectPtr<UStaticMeshComponent> JambRight;

	UPROPERTY(VisibleAnywhere, Category = "Door")
	TObjectPtr<UStaticMeshComponent> Lintel;

	/** Hinge points; the leaves turn around these. */
	UPROPERTY(VisibleAnywhere, Category = "Door")
	TObjectPtr<USceneComponent> HingeLeft;

	UPROPERTY(VisibleAnywhere, Category = "Door")
	TObjectPtr<USceneComponent> HingeRight;

	UPROPERTY(VisibleAnywhere, Category = "Door")
	TObjectPtr<UStaticMeshComponent> LeafLeft;

	UPROPERTY(VisibleAnywhere, Category = "Door")
	TObjectPtr<UStaticMeshComponent> LeafRight;

	UPROPERTY(VisibleAnywhere, Category = "Door")
	TObjectPtr<UBoxComponent> Trigger;

	/** 0 closed, 1 fully open. */
	float OpenAmount = 0.0f;
	float TargetAmount = 0.0f;
	/** +1 swings the leaves towards local +Y, -1 towards -Y. Chosen when the door starts opening. */
	float SwingSign = 1.0f;
};
