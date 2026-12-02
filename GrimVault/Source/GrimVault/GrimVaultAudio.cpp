// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultAudio.h"

#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "AudioThread.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	const TCHAR* SoundAssetPath(EGrimVaultSound Sound)
	{
		switch (Sound)
		{
		case EGrimVaultSound::HeroFootstep: return TEXT("/Game/Audio/Hero/SFX_Hero_Footstep_Stone_01.SFX_Hero_Footstep_Stone_01");
		case EGrimVaultSound::HeroSwordSwing: return TEXT("/Game/Audio/Hero/SFX_Hero_SwordSwing.SFX_Hero_SwordSwing");
		case EGrimVaultSound::HeroSwordHit: return TEXT("/Game/Audio/Hero/SFX_Hero_SwordHit.SFX_Hero_SwordHit");
		case EGrimVaultSound::HeroElementalStrike: return TEXT("/Game/Audio/Hero/SFX_Hero_ElementalStrike.SFX_Hero_ElementalStrike");
		case EGrimVaultSound::HeroRollDodge: return TEXT("/Game/Audio/Hero/SFX_Hero_RollDodge.SFX_Hero_RollDodge");
		case EGrimVaultSound::HeroPerfectDodge: return TEXT("/Game/Audio/Hero/SFX_Hero_PerfectDodge.SFX_Hero_PerfectDodge");
		case EGrimVaultSound::HeroHurt: return TEXT("/Game/Audio/Hero/SFX_Hero_Hurt.SFX_Hero_Hurt");
		case EGrimVaultSound::HeroDeath: return TEXT("/Game/Audio/Hero/SFX_Hero_Death.SFX_Hero_Death");
		case EGrimVaultSound::HeroLevelUp: return TEXT("/Game/Audio/Hero/SFX_Hero_LevelUp.SFX_Hero_LevelUp");

		case EGrimVaultSound::GolemFootstep01: return TEXT("/Game/Audio/Enemies/SFX_Golem_Footstep_01.SFX_Golem_Footstep_01");
		case EGrimVaultSound::GolemFootstep02: return TEXT("/Game/Audio/Enemies/SFX_Golem_Footstep_02.SFX_Golem_Footstep_02");
		case EGrimVaultSound::GolemFootstep03: return TEXT("/Game/Audio/Enemies/SFX_Golem_Footstep_03.SFX_Golem_Footstep_03");
		case EGrimVaultSound::GolemFootstep04: return TEXT("/Game/Audio/Enemies/SFX_Golem_Footstep_04.SFX_Golem_Footstep_04");
		case EGrimVaultSound::GolemRoar: return TEXT("/Game/Audio/Enemies/SFX_Golem_Roar.SFX_Golem_Roar");
		case EGrimVaultSound::GolemLavaVomit: return TEXT("/Game/Audio/Enemies/SFX_Golem_LavaVomit.SFX_Golem_LavaVomit");
		case EGrimVaultSound::GolemLavaPoolLoop: return TEXT("/Game/Audio/Enemies/SFX_Golem_LavaPool_Loop.SFX_Golem_LavaPool_Loop");
		case EGrimVaultSound::GolemDeath: return TEXT("/Game/Audio/Enemies/SFX_Golem_Death.SFX_Golem_Death");

		case EGrimVaultSound::EnvDoorOpen: return TEXT("/Game/Audio/Environment/SFX_Env_Door_Open.SFX_Env_Door_Open");
		case EGrimVaultSound::EnvDoorClose: return TEXT("/Game/Audio/Environment/SFX_Env_Door_Close.SFX_Env_Door_Close");
		case EGrimVaultSound::EnvTorchLoop: return TEXT("/Game/Audio/Environment/SFX_Env_Torch_Loop.SFX_Env_Torch_Loop");
		case EGrimVaultSound::EnvOrbHealth: return TEXT("/Game/Audio/Environment/SFX_Env_Orb_Health.SFX_Env_Orb_Health");
		case EGrimVaultSound::EnvOrbMana: return TEXT("/Game/Audio/Environment/SFX_Env_Orb_Mana.SFX_Env_Orb_Mana");

		case EGrimVaultSound::AmbPitLoop: return TEXT("/Game/Audio/Ambience/AMB_Pit_Loop.AMB_Pit_Loop");
		case EGrimVaultSound::AmbDungeonLoop: return TEXT("/Game/Audio/Ambience/AMB_Dungeon_Loop.AMB_Dungeon_Loop");

		case EGrimVaultSound::MusCathedralLoop: return TEXT("/Game/Audio/Music/MUS_Cathedral_Loop.MUS_Cathedral_Loop");

		case EGrimVaultSound::UIEquip: return TEXT("/Game/Audio/UI/SFX_UI_Equip.SFX_UI_Equip");
		}
		return TEXT("");
	}

	float PickPitch(float PitchMin, float PitchMax)
	{
		return (PitchMax > PitchMin) ? FMath::FRandRange(PitchMin, PitchMax) : PitchMin;
	}

	UWorld* ResolveGameWorld(const UObject* WorldContext)
	{
		if (!WorldContext || !GEngine)
		{
			return nullptr;
		}
		UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
		return (World && World->IsGameWorld()) ? World : nullptr;
	}

	TSet<uint8>& LoggedMissingSounds()
	{
		static TSet<uint8> Missing;
		return Missing;
	}

	// Sound classes made in code, so the volume sliders need no assets. Rooted for the life of the process.
	struct FVolumeClasses
	{
		USoundClass* Master = nullptr;
		USoundClass* Music = nullptr;
		USoundClass* Effects = nullptr;
		float MasterVolume = 1.0f;
		float MusicVolume = 1.0f;
		float EffectsVolume = 1.0f;
	};

	FVolumeClasses& VolumeClasses()
	{
		static FVolumeClasses Classes;
		return Classes;
	}

	USoundClass* NewVolumeClass(const TCHAR* Name)
	{
		USoundClass* Class = NewObject<USoundClass>(GetTransientPackage(),
			MakeUniqueObjectName(GetTransientPackage(), USoundClass::StaticClass(), Name), RF_Transient);
		Class->AddToRoot();
		return Class;
	}

	/** Creates the classes once and (re-)registers them, which also covers audio devices made since the last call. */
	FVolumeClasses& EnsureVolumeClasses()
	{
		FVolumeClasses& Classes = VolumeClasses();
		if (!Classes.Master)
		{
			Classes.Master = NewVolumeClass(TEXT("SC_GrimVaultMaster"));
			Classes.Music = NewVolumeClass(TEXT("SC_GrimVaultMusic"));
			Classes.Effects = NewVolumeClass(TEXT("SC_GrimVaultEffects"));
			Classes.Master->ChildClasses = { Classes.Music, Classes.Effects };
			Classes.Music->ParentClass = Classes.Master;
			Classes.Effects->ParentClass = Classes.Master;
			Classes.Master->Properties.Volume = Classes.MasterVolume;
			Classes.Music->Properties.Volume = Classes.MusicVolume;
			Classes.Effects->Properties.Volume = Classes.EffectsVolume;
		}
		if (FAudioDeviceManager* Devices = FAudioDeviceManager::Get())
		{
			Devices->RegisterSoundClass(Classes.Music);
			Devices->RegisterSoundClass(Classes.Effects);
			Devices->RegisterSoundClass(Classes.Master);
		}
		return Classes;
	}

	TStrongObjectPtr<USoundAttenuation>& CachedAttenuationSlot(EGrimVaultAttenuation Preset)
	{
		static TStrongObjectPtr<USoundAttenuation> Presets[3];
		return Presets[static_cast<uint8>(Preset)];
	}
}

namespace GrimVaultAudio
{
	USoundWave* LoadSound(EGrimVaultSound Sound)
	{
		const TCHAR* Path = SoundAssetPath(Sound);
		if (!Path || *Path == TEXT('\0'))
		{
			return nullptr;
		}
		USoundWave* Wave = Cast<USoundWave>(FSoftObjectPath(Path).TryLoad());
		if (!Wave)
		{
			Wave = Cast<USoundWave>(StaticLoadObject(USoundWave::StaticClass(), nullptr, Path));
		}
		if (!Wave && !LoggedMissingSounds().Contains(static_cast<uint8>(Sound)))
		{
			LoggedMissingSounds().Add(static_cast<uint8>(Sound));
			UE_LOG(LogTemp, Warning, TEXT("GrimVaultAudio missing SoundWave asset: %s"), Path);
		}
		if (Wave)
		{
			const FVolumeClasses& Classes = EnsureVolumeClasses();
			Wave->SoundClassObject = GetCategory(Sound) == EGrimVaultSoundCategory::Music ? Classes.Music : Classes.Effects;

			switch (Sound)
			{
			case EGrimVaultSound::MusCathedralLoop:
				Wave->Priority = 100.0f;
				Wave->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
				Wave->bLooping = true;
				break;
			case EGrimVaultSound::AmbDungeonLoop:
				Wave->Priority = 90.0f;
				Wave->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
				Wave->bLooping = true;
				break;
			case EGrimVaultSound::AmbPitLoop:
				Wave->Priority = 2.0f;
				Wave->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
				Wave->bLooping = true;
				break;
			case EGrimVaultSound::EnvTorchLoop:
			case EGrimVaultSound::GolemLavaPoolLoop:
				Wave->Priority = 0.5f;
				Wave->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
				Wave->bLooping = true;
				break;
			default:
				Wave->Priority = 10.0f;
				break;
			}
		}
		return Wave;
	}

	USoundAttenuation* GetAttenuation(EGrimVaultAttenuation Preset)
	{
		TStrongObjectPtr<USoundAttenuation>& Slot = CachedAttenuationSlot(Preset);
		if (!Slot.IsValid())
		{
			USoundAttenuation* Attenuation = NewObject<USoundAttenuation>(GetTransientPackage(), NAME_None, RF_Transient);
			FSoundAttenuationSettings& Settings = Attenuation->Attenuation;
			Settings.bAttenuate = true;
			Settings.bSpatialize = true;
			Settings.AttenuationShape = EAttenuationShape::Sphere;
			Settings.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;

			switch (Preset)
			{
			case EGrimVaultAttenuation::Combat:
				Settings.AttenuationShapeExtents = FVector(350.0f);
				Settings.FalloffDistance = 2400.0f;
				break;
			case EGrimVaultAttenuation::CloseAmbient:
				Settings.AttenuationShapeExtents = FVector(300.0f);
				Settings.FalloffDistance = 1100.0f;
				break;
			case EGrimVaultAttenuation::PitAmbient:
				Settings.AttenuationShapeExtents = FVector(280.0f);
				Settings.FalloffDistance = 1500.0f;
				break;
			}
			Slot.Reset(Attenuation);
		}
		return Slot.Get();
	}

	void Play2D(const UObject* WorldContext, EGrimVaultSound Sound, float Volume, float PitchMin, float PitchMax)
	{
		UWorld* World = ResolveGameWorld(WorldContext);
		if (!World)
		{
			return;
		}
		if (USoundWave* Wave = LoadSound(Sound))
		{
			UGameplayStatics::PlaySound2D(World, Wave, Volume, PickPitch(PitchMin, PitchMax));
		}
	}

	void PlayAtLocation(const UObject* WorldContext, EGrimVaultSound Sound, const FVector& Location,
		EGrimVaultAttenuation Attenuation, float Volume, float PitchMin, float PitchMax)
	{
		UWorld* World = ResolveGameWorld(WorldContext);
		if (!World)
		{
			return;
		}
		if (USoundWave* Wave = LoadSound(Sound))
		{
			UGameplayStatics::PlaySoundAtLocation(
				World,
				Wave,
				Location,
				FRotator::ZeroRotator,
				Volume,
				PickPitch(PitchMin, PitchMax),
				0.0f,
				GetAttenuation(Attenuation));
		}
	}

	UAudioComponent* SpawnLoopAttached(USceneComponent* AttachTo, EGrimVaultSound Sound,
		EGrimVaultAttenuation Attenuation, float Volume, float RandomStartMax)
	{
		if (!AttachTo || !ResolveGameWorld(AttachTo))
		{
			return nullptr;
		}
		USoundWave* Wave = LoadSound(Sound);
		if (!Wave)
		{
			return nullptr;
		}
		const float StartTime = RandomStartMax > 0.0f ? FMath::FRandRange(0.0f, RandomStartMax) : 0.0f;
		return UGameplayStatics::SpawnSoundAttached(
			Wave,
			AttachTo,
			NAME_None,
			FVector::ZeroVector,
			FRotator::ZeroRotator,
			EAttachLocation::KeepRelativeOffset,
			true,
			Volume,
			1.0f,
			StartTime,
			GetAttenuation(Attenuation),
			nullptr,
			false);
	}

	UAudioComponent* SpawnLoop2D(const UObject* WorldContext, EGrimVaultSound Sound, float Volume)
	{
		UWorld* World = ResolveGameWorld(WorldContext);
		if (!World)
		{
			return nullptr;
		}
		USoundWave* Wave = LoadSound(Sound);
		if (!Wave)
		{
			return nullptr;
		}
		UAudioComponent* Comp = UGameplayStatics::SpawnSound2D(World, Wave, Volume, 1.0f, 0.0f, nullptr, false, false);
		if (Comp)
		{
			Comp->bAllowSpatialization = false;
			Comp->bIsUISound = true;
		}
		return Comp;
	}

	EGrimVaultSoundCategory GetCategory(EGrimVaultSound Sound)
	{
		return Sound == EGrimVaultSound::MusCathedralLoop ? EGrimVaultSoundCategory::Music : EGrimVaultSoundCategory::Effects;
	}

	void SetVolumes(float Master, float Music, float Effects)
	{
		FVolumeClasses& Classes = VolumeClasses();
		Classes.MasterVolume = FMath::Clamp(Master, 0.0f, 1.0f);
		Classes.MusicVolume = FMath::Clamp(Music, 0.0f, 1.0f);
		Classes.EffectsVolume = FMath::Clamp(Effects, 0.0f, 1.0f);
		EnsureVolumeClasses();
		// The audio thread reads the class properties on every update.
		FAudioThread::RunCommandOnAudioThread([Copy = Classes]()
		{
			Copy.Master->Properties.Volume = Copy.MasterVolume;
			Copy.Music->Properties.Volume = Copy.MusicVolume;
			Copy.Effects->Properties.Volume = Copy.EffectsVolume;
		});
	}

	void LogEffectiveVolumes()
	{
		FAudioDevice* Device = GEngine ? GEngine->GetMainAudioDeviceRaw() : nullptr;
		if (!Device)
		{
			UE_LOG(LogTemp, Log, TEXT("GrimVaultAudio: no audio device"));
			return;
		}
		FAudioThread::RunCommandOnAudioThread([Device, Copy = EnsureVolumeClasses()]()
		{
			const FSoundClassProperties* Music = Device->GetSoundClassCurrentProperties(Copy.Music);
			const FSoundClassProperties* Effects = Device->GetSoundClassCurrentProperties(Copy.Effects);
			UE_LOG(LogTemp, Log, TEXT("GrimVaultAudio effective volumes: music=%.3f effects=%.3f (set: master=%.2f music=%.2f effects=%.2f)"),
				Music ? Music->Volume : -1.0f, Effects ? Effects->Volume : -1.0f,
				Copy.MasterVolume, Copy.MusicVolume, Copy.EffectsVolume);
		});
	}
}
