// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultEditorTools.h"

#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "NiagaraSystem.h"
#include "UObject/UObjectHash.h"

FTransform UGrimVaultEditorTools::GetBoneComponentTransform(USkeletalMesh* Mesh, FName Bone)
{
	if (!Mesh)
	{
		return FTransform::Identity;
	}
	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	FTransform Result = FTransform::Identity;
	for (int32 Index = RefSkeleton.FindBoneIndex(Bone); Index != INDEX_NONE; Index = RefSkeleton.GetParentIndex(Index))
	{
		Result = Result * RefSkeleton.GetRefBonePose()[Index];
	}
	return Result;
}

bool UGrimVaultEditorTools::SetMeshSocket(USkeletalMesh* Mesh, FName Socket, FName Bone, const FTransform& ComponentTransform)
{
#if WITH_EDITOR
	if (!Mesh || Mesh->GetRefSkeleton().FindBoneIndex(Bone) == INDEX_NONE)
	{
		return false;
	}
	USkeletalMeshSocket* MeshSocket = Mesh->FindSocket(Socket);
	if (!MeshSocket)
	{
		MeshSocket = NewObject<USkeletalMeshSocket>(Mesh);
		MeshSocket->SocketName = Socket;
		Mesh->AddSocket(MeshSocket);
	}
	const FTransform Relative = ComponentTransform.GetRelativeTransform(GetBoneComponentTransform(Mesh, Bone));
	MeshSocket->BoneName = Bone;
	MeshSocket->RelativeLocation = Relative.GetLocation();
	MeshSocket->RelativeRotation = Relative.Rotator();
	MeshSocket->RelativeScale = FVector::OneVector;
	Mesh->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

FString UGrimVaultEditorTools::GetPropertyText(UObject* Object, FName Property)
{
	FString Text;
	if (const FProperty* Prop = Object ? Object->GetClass()->FindPropertyByName(Property) : nullptr)
	{
		Prop->ExportTextItem_InContainer(Text, Object, nullptr, Object, PPF_None);
	}
	return Text;
}

bool UGrimVaultEditorTools::SetPropertyText(UObject* Object, FName Property, const FString& Text)
{
	const FProperty* Prop = Object ? Object->GetClass()->FindPropertyByName(Property) : nullptr;
	if (!Prop)
	{
		return false;
	}
	Object->Modify();
	return Prop->ImportText_InContainer(*Text, Object, Object, PPF_None) != nullptr;
}

TArray<FName> UGrimVaultEditorTools::GetPropertyNames(UObject* Object)
{
	TArray<FName> Names;
	if (Object)
	{
		for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
		{
			Names.Add(It->GetFName());
		}
	}
	return Names;
}

TArray<UObject*> UGrimVaultEditorTools::GetInnerObjects(UObject* Outer)
{
	TArray<UObject*> Objects;
	if (Outer)
	{
		GetObjectsWithOuter(Outer, Objects, EGetObjectsFlags::IncludeNestedObjects);
	}
	return Objects;
}

void UGrimVaultEditorTools::NotifyChanged(UObject* Object)
{
#if WITH_EDITOR
	if (Object)
	{
		Object->PostEditChange();
	}
#endif
}

void UGrimVaultEditorTools::CompileNiagaraSystem(UObject* System)
{
#if WITH_EDITORONLY_DATA
	if (UNiagaraSystem* Niagara = Cast<UNiagaraSystem>(System))
	{
		Niagara->RequestCompile(true);
		Niagara->WaitForCompilationComplete(true, false);
	}
#endif
}
