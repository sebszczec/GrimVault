// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "GrimVaultGameUserSettings.generated.h"

/** The scalability groups the graphics page shows one row for. */
enum class EGrimVaultQualityGroup : uint8
{
	ViewDistance,
	AntiAliasing,
	Shadows,
	GlobalIllumination,
	Reflections,
	PostProcessing,
	Textures,
	Effects,
	Shading,
	Count,
};

/**
 * Everything the pause menu can change, saved in GameUserSettings.ini next to the engine's own video settings.
 * Registered through GameUserSettingsClassName in DefaultEngine.ini.
 */
UCLASS()
class GRIMVAULT_API UGrimVaultGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	static constexpr int32 MinQuality = 0;
	static constexpr int32 MaxQuality = 4;
	static constexpr float MinRenderScale = 50.0f;
	static constexpr float MaxRenderScale = 100.0f;
	static constexpr float RenderScaleStep = 5.0f;
	static constexpr float BrightnessStep = 0.1f;
	static constexpr float MaxBrightnessOffset = 1.0f;

	/** The live settings object; null only if the engine was not set up to use this class. */
	static UGrimVaultGameUserSettings* Get();

	virtual void SetToDefaults() override;
	virtual void ApplyNonResolutionSettings() override;

	/** Applies the values the engine knows nothing about: volumes, hardware ray tracing, automatic render scale. */
	void ApplyCustomSettings();
	/** Graphics page "Reset to defaults": quality, frame pacing and picture options. Keeps display mode, audio and HUD. */
	void ResetVideoToDefaults();
	void ClampCustomValues();

	/** Render resolution in percent; 0 lets the engine choose from the display resolution. */
	float GetRenderScale() const;
	void SetRenderScale(float Percent);
	/** The next value of the render scale list (Auto, 50 .. 100); stops at both ends. */
	static float StepRenderScale(float Current, int32 Direction);

	int32 GetGroupQuality(EGrimVaultQualityGroup Group) const;
	void SetGroupQuality(EGrimVaultQualityGroup Group, int32 Quality);
	/** The quality shared by every group, or INDEX_NONE when they differ. The render scale does not count. */
	int32 GetQualityPreset() const;
	/** Sets every group to Quality and leaves the render scale alone. */
	void SetQualityPreset(int32 Quality);

	UPROPERTY(Config)
	float MasterVolume = 1.0f;

	UPROPERTY(Config)
	float MusicVolume = 1.0f;

	UPROPERTY(Config)
	float EffectsVolume = 1.0f;

	/** Lumen traces with hardware ray tracing; off falls back to software tracing. */
	UPROPERTY(Config)
	bool bHardwareRayTracing = true;

	UPROPERTY(Config)
	bool bMotionBlur = true;

	UPROPERTY(Config)
	bool bFilmGrain = true;

	/** Added to the dungeon's fixed exposure, in EV. */
	UPROPERTY(Config)
	float BrightnessOffset = 0.0f;

	UPROPERTY(Config)
	bool bShowFps = true;

	UPROPERTY(Config)
	bool bShowDamageNumbers = true;

	UPROPERTY(Config)
	bool bShowEnemyHealthBars = true;

	UPROPERTY(Config)
	bool bShowMinimap = true;

	UPROPERTY(Config)
	bool bShowOrbNumbers = true;

private:
	void SetVideoExtrasToDefaults();
};
