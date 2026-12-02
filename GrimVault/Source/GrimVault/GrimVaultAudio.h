// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

class UAudioComponent;
class USceneComponent;
class USoundAttenuation;
class USoundWave;

enum class EGrimVaultSound : uint8
{
	HeroFootstep,
	HeroSwordSwing,
	HeroSwordHit,
	HeroElementalStrike,
	HeroRollDodge,
	HeroPerfectDodge,
	HeroHurt,
	HeroDeath,
	HeroLevelUp,

	GolemFootstep01,
	GolemFootstep02,
	GolemFootstep03,
	GolemFootstep04,
	GolemRoar,
	GolemLavaVomit,
	GolemLavaPoolLoop,
	GolemDeath,

	EnvDoorOpen,
	EnvDoorClose,
	EnvTorchLoop,
	EnvOrbHealth,
	EnvOrbMana,

	AmbPitLoop,
	AmbDungeonLoop,

	MusCathedralLoop,

	UIEquip,
};

/** The volume slider a sound belongs to; the master slider scales both. */
enum class EGrimVaultSoundCategory : uint8
{
	Music,
	Effects,
};

enum class EGrimVaultAttenuation : uint8
{
	Combat,
	CloseAmbient,
	PitAmbient,
};

/** Central helper for loading GrimVault SoundWave assets, spatial attenuation presets, and playing 2D/3D SFX safely. */
namespace GrimVaultAudio
{
	USoundWave* LoadSound(EGrimVaultSound Sound);
	USoundAttenuation* GetAttenuation(EGrimVaultAttenuation Preset);

	void Play2D(const UObject* WorldContext, EGrimVaultSound Sound, float Volume = 1.0f, float PitchMin = 1.0f, float PitchMax = 1.0f);
	void PlayAtLocation(const UObject* WorldContext, EGrimVaultSound Sound, const FVector& Location,
		EGrimVaultAttenuation Attenuation = EGrimVaultAttenuation::Combat, float Volume = 1.0f,
		float PitchMin = 0.94f, float PitchMax = 1.06f);
	UAudioComponent* SpawnLoopAttached(USceneComponent* AttachTo, EGrimVaultSound Sound,
		EGrimVaultAttenuation Attenuation, float Volume = 1.0f, float RandomStartMax = 0.0f);
	UAudioComponent* SpawnLoop2D(const UObject* WorldContext, EGrimVaultSound Sound, float Volume = 1.0f);

	/** Ambience and UI sounds count as effects. */
	EGrimVaultSoundCategory GetCategory(EGrimVaultSound Sound);
	/** The player's volume settings (0..1). Loops already playing follow at once. */
	void SetVolumes(float Master, float Music, float Effects);
	/** Logs the volumes the audio device is really using (debug). */
	void LogEffectiveVolumes();
}
