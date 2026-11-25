// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GrimVaultEditorTools.generated.h"

class USkeletalMesh;

/**
 * Reflection helpers for the editor Python scripts (unreal.GrimVaultEditorTools).
 * Python cannot read protected properties, and Niagara's lightweight emitters keep their spawn info,
 * modules and renderers in protected properties; these read and write any property as its text form.
 */
UCLASS()
class GRIMVAULT_API UGrimVaultEditorTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** The property's value as text (the format of Copy in the details panel); empty if not found. */
	UFUNCTION(BlueprintCallable, Category = "GrimVault|Editor")
	static FString GetPropertyText(UObject* Object, FName Property);

	/** Sets the property from text, as Paste in the details panel does; false if not found or not parsed. */
	UFUNCTION(BlueprintCallable, Category = "GrimVault|Editor")
	static bool SetPropertyText(UObject* Object, FName Property, const FString& Text);

	/** Names of the object's properties, including protected ones. */
	UFUNCTION(BlueprintCallable, Category = "GrimVault|Editor")
	static TArray<FName> GetPropertyNames(UObject* Object);

	/** Every object inside Outer, at any depth (an asset's emitters, modules, renderers). */
	UFUNCTION(BlueprintCallable, Category = "GrimVault|Editor")
	static TArray<UObject*> GetInnerObjects(UObject* Outer);

	/** Runs the editor's after-change handling, as an edit in the details panel would. */
	UFUNCTION(BlueprintCallable, Category = "GrimVault|Editor")
	static void NotifyChanged(UObject* Object);

	/** Recompiles a Niagara system and waits for it, so it can be saved ready to use. */
	UFUNCTION(BlueprintCallable, Category = "GrimVault|Editor")
	static void CompileNiagaraSystem(UObject* System);

	/** A bone's reference-pose transform in the mesh's component space; identity if the bone is missing. */
	UFUNCTION(BlueprintCallable, Category = "GrimVault|Editor")
	static FTransform GetBoneComponentTransform(USkeletalMesh* Mesh, FName Bone);

	/**
	 * Adds (or moves) a mesh socket on Bone so that, in the reference pose, it sits at ComponentTransform
	 * (component space). False if the bone is missing.
	 */
	UFUNCTION(BlueprintCallable, Category = "GrimVault|Editor")
	static bool SetMeshSocket(USkeletalMesh* Mesh, FName Socket, FName Bone, const FTransform& ComponentTransform);
};
