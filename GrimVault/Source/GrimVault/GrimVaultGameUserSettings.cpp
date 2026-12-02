// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultGameUserSettings.h"

#include "Engine/Engine.h"
#include "GrimVaultAudio.h"
#include "HAL/IConsoleManager.h"

namespace
{
	constexpr int32 DefaultQuality = 3; // Epic

	void SetCVarIfDifferent(const TCHAR* Name, float Value, EConsoleVariableFlags Priority)
	{
		IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name);
		// Setting some of these rebuilds render state, so only real changes go through.
		if (CVar && !FMath::IsNearlyEqual(CVar->GetFloat(), Value))
		{
			CVar->Set(Value, Priority);
		}
	}
}

UGrimVaultGameUserSettings* UGrimVaultGameUserSettings::Get()
{
	return GEngine ? Cast<UGrimVaultGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

void UGrimVaultGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();

	MasterVolume = 1.0f;
	MusicVolume = 1.0f;
	EffectsVolume = 1.0f;
	SetVideoExtrasToDefaults();
	bShowFps = true;
	bShowDamageNumbers = true;
	bShowEnemyHealthBars = true;
	bShowMinimap = true;
	bShowOrbNumbers = true;
}

void UGrimVaultGameUserSettings::SetVideoExtrasToDefaults()
{
	bHardwareRayTracing = true;
	bMotionBlur = true;
	bFilmGrain = true;
	BrightnessOffset = 0.0f;
}

void UGrimVaultGameUserSettings::ResetVideoToDefaults()
{
	SetQualityPreset(DefaultQuality);
	SetRenderScale(0.0f);
	SetVSyncEnabled(false);
	SetFrameRateLimit(0.0f);
	SetVideoExtrasToDefaults();
}

void UGrimVaultGameUserSettings::ClampCustomValues()
{
	MasterVolume = FMath::Clamp(MasterVolume, 0.0f, 1.0f);
	MusicVolume = FMath::Clamp(MusicVolume, 0.0f, 1.0f);
	EffectsVolume = FMath::Clamp(EffectsVolume, 0.0f, 1.0f);
	BrightnessOffset = FMath::Clamp(BrightnessOffset, -MaxBrightnessOffset, MaxBrightnessOffset);
}

void UGrimVaultGameUserSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();
	ApplyCustomSettings();
}

void UGrimVaultGameUserSettings::ApplyCustomSettings()
{
	ClampCustomValues();
	GrimVaultAudio::SetVolumes(MasterVolume, MusicVolume, EffectsVolume);
	SetCVarIfDifferent(TEXT("r.Lumen.HardwareRayTracing"), bHardwareRayTracing ? 1.0f : 0.0f, ECVF_SetByGameSetting);
	// The engine skips a render scale of 0, so going back to automatic has to be done here.
	if (GetRenderScale() <= 0.0f)
	{
		SetCVarIfDifferent(TEXT("r.ScreenPercentage"), 0.0f, ECVF_SetByScalability);
	}
}

float UGrimVaultGameUserSettings::GetRenderScale() const
{
	return ScalabilityQuality.ResolutionQuality;
}

void UGrimVaultGameUserSettings::SetRenderScale(float Percent)
{
	ScalabilityQuality.ResolutionQuality = Percent <= 0.0f ? 0.0f : FMath::Clamp(Percent, MinRenderScale, MaxRenderScale);
}

float UGrimVaultGameUserSettings::StepRenderScale(float Current, int32 Direction)
{
	// Index 0 is Auto, then 50, 55 .. 100.
	const int32 Last = 1 + FMath::RoundToInt((MaxRenderScale - MinRenderScale) / RenderScaleStep);
	const int32 Index = Current <= 0.0f
		? 0
		: 1 + FMath::Clamp(FMath::RoundToInt((Current - MinRenderScale) / RenderScaleStep), 0, Last - 1);
	const int32 Next = FMath::Clamp(Index + Direction, 0, Last);
	return Next == 0 ? 0.0f : MinRenderScale + (Next - 1) * RenderScaleStep;
}

int32 UGrimVaultGameUserSettings::GetGroupQuality(EGrimVaultQualityGroup Group) const
{
	switch (Group)
	{
	case EGrimVaultQualityGroup::ViewDistance: return GetViewDistanceQuality();
	case EGrimVaultQualityGroup::AntiAliasing: return GetAntiAliasingQuality();
	case EGrimVaultQualityGroup::Shadows: return GetShadowQuality();
	case EGrimVaultQualityGroup::GlobalIllumination: return GetGlobalIlluminationQuality();
	case EGrimVaultQualityGroup::Reflections: return GetReflectionQuality();
	case EGrimVaultQualityGroup::PostProcessing: return GetPostProcessingQuality();
	case EGrimVaultQualityGroup::Textures: return GetTextureQuality();
	case EGrimVaultQualityGroup::Effects: return GetVisualEffectQuality();
	case EGrimVaultQualityGroup::Shading: return GetShadingQuality();
	default: return DefaultQuality;
	}
}

void UGrimVaultGameUserSettings::SetGroupQuality(EGrimVaultQualityGroup Group, int32 Quality)
{
	Quality = FMath::Clamp(Quality, MinQuality, MaxQuality);
	switch (Group)
	{
	case EGrimVaultQualityGroup::ViewDistance: SetViewDistanceQuality(Quality); break;
	case EGrimVaultQualityGroup::AntiAliasing: SetAntiAliasingQuality(Quality); break;
	case EGrimVaultQualityGroup::Shadows: SetShadowQuality(Quality); break;
	case EGrimVaultQualityGroup::GlobalIllumination: SetGlobalIlluminationQuality(Quality); break;
	case EGrimVaultQualityGroup::Reflections: SetReflectionQuality(Quality); break;
	case EGrimVaultQualityGroup::PostProcessing: SetPostProcessingQuality(Quality); break;
	case EGrimVaultQualityGroup::Textures: SetTextureQuality(Quality); break;
	case EGrimVaultQualityGroup::Effects: SetVisualEffectQuality(Quality); break;
	case EGrimVaultQualityGroup::Shading: SetShadingQuality(Quality); break;
	default: break;
	}
}

int32 UGrimVaultGameUserSettings::GetQualityPreset() const
{
	const int32 First = GetGroupQuality(EGrimVaultQualityGroup::ViewDistance);
	for (int32 Index = 1; Index < static_cast<int32>(EGrimVaultQualityGroup::Count); ++Index)
	{
		if (GetGroupQuality(static_cast<EGrimVaultQualityGroup>(Index)) != First)
		{
			return INDEX_NONE;
		}
	}
	return First;
}

void UGrimVaultGameUserSettings::SetQualityPreset(int32 Quality)
{
	for (int32 Index = 0; Index < static_cast<int32>(EGrimVaultQualityGroup::Count); ++Index)
	{
		SetGroupQuality(static_cast<EGrimVaultQualityGroup>(Index), Quality);
	}
	// Groups without a row of their own follow the preset.
	Quality = FMath::Clamp(Quality, MinQuality, MaxQuality);
	SetFoliageQuality(Quality);
	SetLandscapeQuality(Quality);
}
