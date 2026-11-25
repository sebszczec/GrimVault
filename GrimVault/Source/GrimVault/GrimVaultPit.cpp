// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultPit.h"

#include "Components/StaticMeshComponent.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"

AGrimVaultPit::AGrimVaultPit()
{
	StairsMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Dungeon/Cathedral/StairsDown/SM_Cathedral_StairsDown.SM_Cathedral_StairsDown")));
	Collection = TSoftObjectPtr<UMaterialParameterCollection>(FSoftObjectPath(TEXT("/Game/Dungeon/MPC_Dungeon.MPC_Dungeon")));
}

void AGrimVaultPit::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	SetFloorHole();
}

void AGrimVaultPit::BeginPlay()
{
	Super::BeginPlay();
	SetFloorHole();
}

void AGrimVaultPit::SetFloorHole()
{
	if (UMaterialParameterCollection* Asset = Collection.LoadSynchronous())
	{
		const FTransform& MeshTransform = Mesh->GetComponentTransform();
		const FVector Centre = MeshTransform.TransformPosition(FVector(HoleCentre, 0.0f));
		const FVector Extent = MeshTransform.TransformVector(FVector(HoleExtent, 0.0f)).GetAbs();
		UKismetMaterialLibrary::SetVectorParameterValue(this, Asset, TEXT("PitHole"),
			FLinearColor(Centre.X, Centre.Y, Extent.X, Extent.Y));
	}
}
