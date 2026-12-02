// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultAudio.h"
#include "GrimVaultGameUserSettings.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrimVaultSettingsTest, "GrimVault.Settings.Values",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FGrimVaultSettingsTest::RunTest(const FString& Parameters)
{
	// A throwaway object: nothing here is applied to the engine or saved.
	UGrimVaultGameUserSettings* Settings = NewObject<UGrimVaultGameUserSettings>(GetTransientPackage());
	Settings->SetToDefaults();
	TestEqual(TEXT("Default master volume"), Settings->MasterVolume, 1.0f);
	TestTrue(TEXT("FPS counter on by default"), Settings->bShowFps);
	TestTrue(TEXT("Hardware ray tracing on by default"), Settings->bHardwareRayTracing);

	Settings->MusicVolume = 3.0f;
	Settings->EffectsVolume = -1.0f;
	Settings->BrightnessOffset = 5.0f;
	Settings->ClampCustomValues();
	TestEqual(TEXT("Volume clamps high"), Settings->MusicVolume, 1.0f);
	TestEqual(TEXT("Volume clamps low"), Settings->EffectsVolume, 0.0f);
	TestEqual(TEXT("Brightness clamps"), Settings->BrightnessOffset, UGrimVaultGameUserSettings::MaxBrightnessOffset);

	Settings->SetRenderScale(0.0f);
	Settings->SetQualityPreset(2);
	TestEqual(TEXT("Preset with automatic render scale"), Settings->GetQualityPreset(), 2);
	Settings->SetRenderScale(75.0f);
	Settings->SetQualityPreset(1);
	TestEqual(TEXT("Preset keeps the render scale"), Settings->GetRenderScale(), 75.0f);
	Settings->SetGroupQuality(EGrimVaultQualityGroup::Shadows, 3);
	TestEqual(TEXT("Mixed groups are custom"), Settings->GetQualityPreset(), static_cast<int32>(INDEX_NONE));
	Settings->SetGroupQuality(EGrimVaultQualityGroup::Shadows, 99);
	TestEqual(TEXT("Quality clamps"), Settings->GetGroupQuality(EGrimVaultQualityGroup::Shadows), UGrimVaultGameUserSettings::MaxQuality);

	TestEqual(TEXT("Auto steps to the lowest scale"), UGrimVaultGameUserSettings::StepRenderScale(0.0f, 1), 50.0f);
	TestEqual(TEXT("Lowest scale steps back to auto"), UGrimVaultGameUserSettings::StepRenderScale(50.0f, -1), 0.0f);
	TestEqual(TEXT("Auto is the lower end"), UGrimVaultGameUserSettings::StepRenderScale(0.0f, -1), 0.0f);
	TestEqual(TEXT("100 is the upper end"), UGrimVaultGameUserSettings::StepRenderScale(100.0f, 1), 100.0f);

	TestTrue(TEXT("Music has its own slider"),
		GrimVaultAudio::GetCategory(EGrimVaultSound::MusCathedralLoop) == EGrimVaultSoundCategory::Music);
	TestTrue(TEXT("Ambience is an effect"),
		GrimVaultAudio::GetCategory(EGrimVaultSound::AmbDungeonLoop) == EGrimVaultSoundCategory::Effects);
	return true;
}

#endif
