// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericWindow.h"
#include "SGrimVaultMenuRow.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class AGrimVaultPlayerController;
class SScrollBox;
class UGrimVaultGameUserSettings;
enum class EGrimVaultQualityGroup : uint8;

enum class EGrimVaultMenuPage : uint8
{
	Root,
	Graphics,
	Audio,
	Controls,
	Gameplay,
};

/**
 * The pause menu: resume, character window, graphics / audio / controls / HUD pages, restart and quit.
 * Esc or B goes back one level, Start resumes. Video changes apply at once, except window mode and resolution,
 * which need "Apply" and are taken back unless confirmed within a few seconds. Settings are saved on leaving a page.
 */
class SGrimVaultPauseMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGrimVaultPauseMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AGrimVaultPlayerController>, Controller)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Puts the keyboard / gamepad focus back on the row that last had it. */
	void RestoreFocus();
	/** Takes back an unconfirmed display change and saves; call before the menu goes away. */
	void Commit();

#if !UE_BUILD_SHIPPING
	/** For -PauseMenuShot: performs a named step and returns the seconds to wait before the screenshot. */
	double RunTestStep(const FString& Step);
	FString DescribeTestState() const;
#endif

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	enum class EDialog : uint8
	{
		None,
		Restart,
		Quit,
		KeepDisplay,
	};

	void ShowPage(EGrimVaultMenuPage NewPage);
	void ShowDialog(EDialog NewDialog);
	void Rebuild(int32 FocusIndex);
	void BuildRoot();
	void BuildGraphics();
	void BuildAudio();
	void BuildControls();
	void BuildGameplay();
	void BuildDialog();
	void Back();
	void Resume();

	TSharedRef<SGrimVaultMenuRow> AddRow(const SGrimVaultMenuRow::FArguments& Args);
	void AddButton(const TCHAR* Label, TFunction<void()> OnActivate, bool bEnabled = true);
	void AddStepper(const FString& Label, TFunction<FString()> Value, TFunction<void(int32)> OnStep,
		bool bEnabled = true, TFunction<float()> Fraction = nullptr);
	/** An On / Off row for a bool of the user settings. */
	void AddToggle(const TCHAR* Label, bool UGrimVaultGameUserSettings::* Member, bool bVideo, bool bEnabled = true);
	void AddHeading(const TCHAR* Text);
	void AddQualityRow(const TCHAR* Label, EGrimVaultQualityGroup Group);
	void AddVolumeRow(const TCHAR* Label, float UGrimVaultGameUserSettings::* Member, bool bPreview);
	TSharedPtr<SWidget> FindNeighbour(const SWidget* From, int32 Direction);
	int32 GetFocusedRow() const;
	void FocusRow(int32 Index);

	/** Pushes the video settings to the engine and the dungeon's post process. */
	void ApplyVideo();
	void SaveIfDirty();
	void LoadPendingDisplay();
	TArray<FIntPoint> GetResolutions() const;
	void ApplyDisplay();
	void KeepDisplay();
	void RevertDisplay();
	EActiveTimerReturnType TickDisplayCountdown(double CurrentTime, float DeltaTime);

	TWeakObjectPtr<AGrimVaultPlayerController> Controller;
	TSharedPtr<SScrollBox> List;
	TArray<TSharedPtr<SGrimVaultMenuRow>> Rows;

	EGrimVaultMenuPage Page = EGrimVaultMenuPage::Root;
	EDialog Dialog = EDialog::None;
	/** The root row to return to from a page or dialog. */
	int32 RootRow = 0;
	int32 LastRow = 0;
	bool bDirty = false;
	float LastPreviewTime = 0.0f;

	EWindowMode::Type PendingWindowMode = EWindowMode::WindowedFullscreen;
	FIntPoint PendingResolution = FIntPoint::ZeroValue;
	/** What a revert returns to. Not left to the engine, which confirms a window resize on its own. */
	EWindowMode::Type PreviousWindowMode = EWindowMode::WindowedFullscreen;
	FIntPoint PreviousResolution = FIntPoint::ZeroValue;
	/** FPlatformTime of the automatic revert; real time, as the game is paused. */
	double DisplayDeadline = 0.0;
};
