// Fill out your copyright notice in the Description page of Project Settings.

#include "SGrimVaultPauseMenu.h"

#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GrimVaultAudio.h"
#include "GrimVaultGameModeBase.h"
#include "GrimVaultGameUserSettings.h"
#include "GrimVaultPlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "RenderUtils.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "UnrealClient.h"
#include "UnrealEngine.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr float PanelWidth = 760.0f;
	constexpr float MenuPanelHeight = 660.0f;
	constexpr float DisplayConfirmSeconds = 15.0f;
	constexpr float VolumeStep = 0.05f;
	constexpr float MenuGamepadActivityThreshold = 0.35f;

	const FLinearColor MenuHeaderColor(0.95f, 0.78f, 0.35f);
	const FLinearColor MenuDimColor(0.6f, 0.6f, 0.6f);

	const float FrameLimits[] = { 0.0f, 30.0f, 60.0f, 120.0f, 144.0f, 164.0f, 165.0f, 240.0f };

	FString OnOff(bool bOn)
	{
		return bOn ? TEXT("On") : TEXT("Off");
	}

	FString QualityName(int32 Quality)
	{
		static const TCHAR* Names[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic") };
		return Quality >= 0 && Quality < UE_ARRAY_COUNT(Names) ? Names[Quality] : TEXT("Custom");
	}

	FString WindowModeName(EWindowMode::Type Mode)
	{
		switch (Mode)
		{
		case EWindowMode::Fullscreen: return TEXT("Fullscreen");
		case EWindowMode::WindowedFullscreen: return TEXT("Borderless");
		default: return TEXT("Windowed");
		}
	}

	FString ResolutionName(const FIntPoint& Resolution)
	{
		return FString::Printf(TEXT("%d x %d"), Resolution.X, Resolution.Y);
	}

	UGrimVaultGameUserSettings* Settings()
	{
		return UGrimVaultGameUserSettings::Get();
	}
}

void SGrimVaultPauseMenu::Construct(const FArguments& InArgs)
{
	Controller = InArgs._Controller;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.Padding(16.0f)
		[
			// Shrinks on small windows.
			SNew(SScaleBox)
			.Stretch(EStretch::ScaleToFit)
			.StretchDirection(EStretchDirection::DownOnly)
			[
				SNew(SBox)
				.WidthOverride(PanelWidth)
				.HeightOverride(MenuPanelHeight)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.04f, 0.04f, 0.055f, 0.97f))
					.Padding(20.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 0.0f, 0.0f, 14.0f)
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
							.ColorAndOpacity(FSlateColor(MenuHeaderColor))
							.Text_Lambda([this]()
							{
								switch (Page)
								{
								case EGrimVaultMenuPage::Graphics: return FText::FromString(TEXT("GRAPHICS"));
								case EGrimVaultMenuPage::Audio: return FText::FromString(TEXT("AUDIO"));
								case EGrimVaultMenuPage::Controls: return FText::FromString(TEXT("CONTROLS"));
								case EGrimVaultMenuPage::Gameplay: return FText::FromString(TEXT("GAMEPLAY & HUD"));
								default: return FText::FromString(TEXT("PAUSED"));
								}
							})
						]
						+ SVerticalBox::Slot().FillHeight(1.0f)
						[
							SAssignNew(List, SScrollBox)
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 12.0f, 0.0f, 0.0f)
						[
							SNew(STextBlock)
							.ColorAndOpacity(FSlateColor(MenuDimColor))
							.Text_Lambda([this]()
							{
								const AGrimVaultPlayerController* Owner = Controller.Get();
								return FText::FromString(Owner && Owner->IsUsingGamepad()
									? TEXT("A select    Left / Right change    B back    Start resume")
									: TEXT("Click / Enter select    Left / Right change    Esc back"));
							})
						]
					]
				]
			]
		]
	];

	Rebuild(0);
}

// ---- Navigation --------------------------------------------------------------------------------

void SGrimVaultPauseMenu::ShowPage(EGrimVaultMenuPage NewPage)
{
	if (Page == EGrimVaultMenuPage::Root && NewPage != Page)
	{
		RootRow = FMath::Max(0, GetFocusedRow());
	}
	SaveIfDirty();
	Page = NewPage;
	Dialog = EDialog::None;
	if (Page == EGrimVaultMenuPage::Graphics)
	{
		LoadPendingDisplay();
	}
	Rebuild(Page == EGrimVaultMenuPage::Root ? RootRow : 0);
}

void SGrimVaultPauseMenu::ShowDialog(EDialog NewDialog)
{
	if (Dialog == EDialog::None && Page == EGrimVaultMenuPage::Root)
	{
		RootRow = FMath::Max(0, GetFocusedRow());
	}
	Dialog = NewDialog;
	// Both buttons dialogs start on the second, harmless one (Cancel / Revert).
	Rebuild(Dialog == EDialog::None ? (Page == EGrimVaultMenuPage::Root ? RootRow : 0) : 1);
}

void SGrimVaultPauseMenu::Rebuild(int32 FocusIndex)
{
	List->ClearChildren();
	Rows.Reset();

	if (Dialog != EDialog::None)
	{
		BuildDialog();
	}
	else
	{
		switch (Page)
		{
		case EGrimVaultMenuPage::Root: BuildRoot(); break;
		case EGrimVaultMenuPage::Graphics: BuildGraphics(); break;
		case EGrimVaultMenuPage::Audio: BuildAudio(); break;
		case EGrimVaultMenuPage::Controls: BuildControls(); break;
		case EGrimVaultMenuPage::Gameplay: BuildGameplay(); break;
		}
	}
	List->ScrollToStart();
	LastRow = FocusIndex;
	FocusRow(FocusIndex);
}

void SGrimVaultPauseMenu::Back()
{
	if (Dialog == EDialog::KeepDisplay)
	{
		RevertDisplay();
	}
	else if (Dialog != EDialog::None)
	{
		ShowDialog(EDialog::None);
	}
	else if (Page != EGrimVaultMenuPage::Root)
	{
		ShowPage(EGrimVaultMenuPage::Root);
	}
	else
	{
		Resume();
	}
}

void SGrimVaultPauseMenu::Resume()
{
	if (AGrimVaultPlayerController* Owner = Controller.Get())
	{
		Owner->ClosePauseMenu();
	}
}

void SGrimVaultPauseMenu::Commit()
{
	if (Dialog == EDialog::KeepDisplay)
	{
		RevertDisplay();
	}
	SaveIfDirty();
}

int32 SGrimVaultPauseMenu::GetFocusedRow() const
{
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		if (Rows[Index]->HasKeyboardFocus())
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

void SGrimVaultPauseMenu::FocusRow(int32 Index)
{
	if (Rows.IsEmpty())
	{
		return;
	}
	Index = FMath::Clamp(Index, 0, Rows.Num() - 1);
	// The row itself, or the next one that can take focus.
	for (int32 Step = 0; Step < Rows.Num(); ++Step)
	{
		const int32 Candidate = (Index + Step) % Rows.Num();
		if (Rows[Candidate]->IsEnabled())
		{
			LastRow = Candidate;
			FSlateApplication::Get().SetKeyboardFocus(Rows[Candidate], EFocusCause::Navigation);
			List->ScrollDescendantIntoView(Rows[Candidate], false);
			return;
		}
	}
}

void SGrimVaultPauseMenu::RestoreFocus()
{
	FocusRow(LastRow);
}

TSharedPtr<SWidget> SGrimVaultPauseMenu::FindNeighbour(const SWidget* From, int32 Direction)
{
	const int32 Start = Rows.IndexOfByPredicate([From](const TSharedPtr<SGrimVaultMenuRow>& Row) { return Row.Get() == From; });
	if (Start == INDEX_NONE)
	{
		return nullptr;
	}
	// Wraps around at both ends.
	for (int32 Step = 1; Step < Rows.Num(); ++Step)
	{
		const int32 Candidate = ((Start + Direction * Step) % Rows.Num() + Rows.Num()) % Rows.Num();
		if (Rows[Candidate]->IsEnabled())
		{
			LastRow = Candidate;
			List->ScrollDescendantIntoView(Rows[Candidate], false);
			return Rows[Candidate];
		}
	}
	return nullptr;
}

FReply SGrimVaultPauseMenu::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	AGrimVaultPlayerController* Owner = Controller.Get();
	if (!Owner)
	{
		return FReply::Unhandled();
	}
	Owner->NotifyInputDevice(Key.IsGamepadKey());

	bool bResume = Key == EKeys::Gamepad_Special_Right;
#if WITH_EDITOR
	bResume |= Key == EKeys::P;
#endif
	const bool bBack = Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right;
	if (!bResume && !bBack && Key != EKeys::Tilde)
	{
		return FReply::Unhandled();
	}
	if (InKeyEvent.IsRepeat())
	{
		return FReply::Handled();
	}
	if (Key == EKeys::Tilde)
	{
		Owner->OpenConsole();
	}
	else if (bResume)
	{
		Resume();
	}
	else
	{
		Back();
	}
	return FReply::Handled();
}

FReply SGrimVaultPauseMenu::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (AGrimVaultPlayerController* Owner = Controller.Get())
	{
		Owner->NotifyInputDevice(false);
	}
	return FReply::Unhandled();
}

FReply SGrimVaultPauseMenu::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	AGrimVaultPlayerController* Owner = Controller.Get();
	if (Owner && !MouseEvent.GetCursorDelta().IsZero())
	{
		Owner->NotifyInputDevice(false);
	}
	return FReply::Unhandled();
}

FReply SGrimVaultPauseMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// A click beside the rows goes no further.
	return FReply::Handled();
}

FReply SGrimVaultPauseMenu::OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogEvent)
{
	AGrimVaultPlayerController* Owner = Controller.Get();
	if (Owner && FMath::Abs(InAnalogEvent.GetAnalogValue()) > MenuGamepadActivityThreshold)
	{
		Owner->NotifyInputDevice(true);
	}
	return FReply::Unhandled();
}

FCursorReply SGrimVaultPauseMenu::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	const AGrimVaultPlayerController* Owner = Controller.Get();
	return FCursorReply::Cursor(Owner && Owner->IsUsingGamepad() ? EMouseCursor::None : EMouseCursor::Default);
}

void SGrimVaultPauseMenu::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	const AGrimVaultPlayerController* Owner = Controller.Get();
	if (!Owner || Owner->IsConsoleOpen() || Owner->IsCharacterWindowOpen())
	{
		return;
	}
	const int32 Focused = GetFocusedRow();
	if (Focused != INDEX_NONE)
	{
		LastRow = Focused;
	}
	else if (HasKeyboardFocus() || HasFocusedDescendants())
	{
		// A click beside the rows left the focus on nothing a gamepad can use.
		FocusRow(LastRow);
	}
}

// ---- Rows --------------------------------------------------------------------------------------

TSharedRef<SGrimVaultMenuRow> SGrimVaultPauseMenu::AddRow(const SGrimVaultMenuRow::FArguments& Args)
{
	TSharedRef<SGrimVaultMenuRow> Row = SArgumentNew(Args, SGrimVaultMenuRow);
	List->AddSlot().Padding(0.0f, 2.0f, 6.0f, 2.0f)[Row];
	Rows.Add(Row);
	return Row;
}

void SGrimVaultPauseMenu::AddButton(const TCHAR* Label, TFunction<void()> OnActivate, bool bEnabled)
{
	AddRow(SGrimVaultMenuRow::FArguments()
		.Label(FText::FromString(Label))
		.IsEnabled(bEnabled)
		.OnNeighbour(this, &SGrimVaultPauseMenu::FindNeighbour)
		.OnActivate(FSimpleDelegate::CreateLambda(MoveTemp(OnActivate))));
}

void SGrimVaultPauseMenu::AddStepper(const FString& Label, TFunction<FString()> Value, TFunction<void(int32)> OnStep,
	bool bEnabled, TFunction<float()> Fraction)
{
	AddRow(SGrimVaultMenuRow::FArguments()
		.Label(FText::FromString(Label))
		.Value_Lambda([Value]() { return FText::FromString(Value()); })
		.Fraction(MoveTemp(Fraction))
		.IsEnabled(bEnabled)
		.OnNeighbour(this, &SGrimVaultPauseMenu::FindNeighbour)
		.OnStep(FOnGrimVaultMenuStep::CreateLambda(MoveTemp(OnStep))));
}

void SGrimVaultPauseMenu::AddToggle(const TCHAR* Label, bool UGrimVaultGameUserSettings::* Member, bool bVideo, bool bEnabled)
{
	AddStepper(Label,
		[Member]() { return Settings() ? OnOff(Settings()->*Member) : FString(); },
		[this, Member, bVideo](int32)
		{
			if (UGrimVaultGameUserSettings* User = Settings())
			{
				User->*Member = !(User->*Member);
				bDirty = true;
				if (bVideo)
				{
					ApplyVideo();
				}
			}
		},
		bEnabled);
}

void SGrimVaultPauseMenu::AddHeading(const TCHAR* Text)
{
	List->AddSlot().Padding(0.0f, 10.0f, 6.0f, 4.0f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(Text))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
		.ColorAndOpacity(FSlateColor(MenuHeaderColor))
	];
}

// ---- Pages -------------------------------------------------------------------------------------

void SGrimVaultPauseMenu::BuildRoot()
{
	AddButton(TEXT("Resume"), [this]() { Resume(); });
	AddButton(TEXT("Character"), [this]()
	{
		if (AGrimVaultPlayerController* Owner = Controller.Get())
		{
			LastRow = 1;
			Owner->OpenCharacterFromPause();
		}
	});
	AddButton(TEXT("Graphics"), [this]() { ShowPage(EGrimVaultMenuPage::Graphics); });
	AddButton(TEXT("Audio"), [this]() { ShowPage(EGrimVaultMenuPage::Audio); });
	AddButton(TEXT("Controls"), [this]() { ShowPage(EGrimVaultMenuPage::Controls); });
	AddButton(TEXT("Gameplay & HUD"), [this]() { ShowPage(EGrimVaultMenuPage::Gameplay); });
	AddButton(TEXT("Restart level"), [this]() { ShowDialog(EDialog::Restart); });
	AddButton(TEXT("Quit game"), [this]() { ShowDialog(EDialog::Quit); });
}

void SGrimVaultPauseMenu::AddQualityRow(const TCHAR* Label, EGrimVaultQualityGroup Group)
{
	AddStepper(Label,
		[Group]() { return Settings() ? QualityName(Settings()->GetGroupQuality(Group)) : FString(); },
		[this, Group](int32 Direction)
		{
			if (UGrimVaultGameUserSettings* User = Settings())
			{
				const int32 Old = User->GetGroupQuality(Group);
				User->SetGroupQuality(Group, Old + Direction);
				if (User->GetGroupQuality(Group) != Old)
				{
					ApplyVideo();
				}
			}
		});
}

void SGrimVaultPauseMenu::BuildGraphics()
{
	UGrimVaultGameUserSettings* User = Settings();
	if (!User)
	{
		AddButton(TEXT("Settings unavailable - Back"), [this]() { Back(); });
		return;
	}
	// The editor's viewport is not the game's window.
	const UWorld* World = Controller.IsValid() ? Controller->GetWorld() : nullptr;
	const bool bOwnWindow = World && !World->IsPlayInEditor();

	AddHeading(TEXT("DISPLAY"));
	AddStepper(TEXT("Window mode"),
		[this]() { return WindowModeName(PendingWindowMode); },
		[this](int32 Direction)
		{
			const int32 Count = EWindowMode::NumWindowModes;
			PendingWindowMode = EWindowMode::ConvertIntToWindowMode((static_cast<int32>(PendingWindowMode) + Direction + Count) % Count);
			if (PendingWindowMode == EWindowMode::WindowedFullscreen && Settings())
			{
				PendingResolution = Settings()->GetDesktopResolution();
			}
			// The resolution row depends on the mode.
			Rebuild(FMath::Max(0, GetFocusedRow()));
		},
		bOwnWindow);
	AddStepper(TEXT("Resolution"),
		[this]() { return ResolutionName(PendingResolution); },
		[this](int32 Direction)
		{
			const TArray<FIntPoint> Resolutions = GetResolutions();
			const int32 Index = Resolutions.IndexOfByKey(PendingResolution);
			if (!Resolutions.IsEmpty())
			{
				PendingResolution = Resolutions[FMath::Clamp(Index + Direction, 0, Resolutions.Num() - 1)];
			}
		},
		bOwnWindow && PendingWindowMode != EWindowMode::WindowedFullscreen);
	AddButton(TEXT("Apply display changes"), [this]() { ApplyDisplay(); }, bOwnWindow);
	AddStepper(TEXT("VSync"),
		[]() { return Settings() ? OnOff(Settings()->IsVSyncEnabled()) : FString(); },
		[this](int32)
		{
			if (UGrimVaultGameUserSettings* S = Settings())
			{
				S->SetVSyncEnabled(!S->IsVSyncEnabled());
				ApplyVideo();
			}
		});
	AddStepper(TEXT("Frame rate limit"),
		[]()
		{
			const float Limit = Settings() ? Settings()->GetFrameRateLimit() : 0.0f;
			return Limit <= 0.0f ? FString(TEXT("Unlimited")) : FString::Printf(TEXT("%.0f fps"), Limit);
		},
		[this](int32 Direction)
		{
			if (UGrimVaultGameUserSettings* S = Settings())
			{
				TArray<float> Limits(FrameLimits, UE_ARRAY_COUNT(FrameLimits));
				Limits.AddUnique(S->GetFrameRateLimit());
				Limits.Sort();
				const int32 Index = Limits.IndexOfByKey(S->GetFrameRateLimit());
				S->SetFrameRateLimit(Limits[FMath::Clamp(Index + Direction, 0, Limits.Num() - 1)]);
				ApplyVideo();
			}
		});

	AddHeading(TEXT("QUALITY"));
	AddStepper(TEXT("Quality preset"),
		[]() { return Settings() ? QualityName(Settings()->GetQualityPreset()) : FString(); },
		[this](int32 Direction)
		{
			if (UGrimVaultGameUserSettings* S = Settings())
			{
				const int32 Current = S->GetQualityPreset();
				// From a custom mix, either direction starts at Epic.
				const int32 Next = Current == INDEX_NONE ? 3
					: FMath::Clamp(Current + Direction, UGrimVaultGameUserSettings::MinQuality, UGrimVaultGameUserSettings::MaxQuality);
				if (Next != Current)
				{
					S->SetQualityPreset(Next);
					ApplyVideo();
				}
			}
		});
	AddStepper(TEXT("Render scale (TSR)"),
		[]()
		{
			const float Scale = Settings() ? Settings()->GetRenderScale() : 0.0f;
			return Scale <= 0.0f ? FString(TEXT("Auto")) : FString::Printf(TEXT("%.0f %%"), Scale);
		},
		[this](int32 Direction)
		{
			if (UGrimVaultGameUserSettings* S = Settings())
			{
				const float Next = UGrimVaultGameUserSettings::StepRenderScale(S->GetRenderScale(), Direction);
				if (Next != S->GetRenderScale())
				{
					S->SetRenderScale(Next);
					ApplyVideo();
				}
			}
		});
	AddQualityRow(TEXT("View distance"), EGrimVaultQualityGroup::ViewDistance);
	AddQualityRow(TEXT("Anti-aliasing"), EGrimVaultQualityGroup::AntiAliasing);
	AddQualityRow(TEXT("Shadows"), EGrimVaultQualityGroup::Shadows);
	AddQualityRow(TEXT("Global illumination"), EGrimVaultQualityGroup::GlobalIllumination);
	AddQualityRow(TEXT("Reflections"), EGrimVaultQualityGroup::Reflections);
	AddQualityRow(TEXT("Post processing"), EGrimVaultQualityGroup::PostProcessing);
	AddQualityRow(TEXT("Textures"), EGrimVaultQualityGroup::Textures);
	AddQualityRow(TEXT("Effects"), EGrimVaultQualityGroup::Effects);
	AddQualityRow(TEXT("Shading"), EGrimVaultQualityGroup::Shading);

	AddHeading(TEXT("PICTURE"));
	AddToggle(TEXT("Hardware ray tracing (Lumen)"), &UGrimVaultGameUserSettings::bHardwareRayTracing, true, IsRayTracingAllowed());
	AddToggle(TEXT("Motion blur"), &UGrimVaultGameUserSettings::bMotionBlur, true);
	AddToggle(TEXT("Film grain"), &UGrimVaultGameUserSettings::bFilmGrain, true);
	AddStepper(TEXT("Brightness"),
		[]() { return Settings() ? FString::Printf(TEXT("%+.1f"), Settings()->BrightnessOffset) : FString(); },
		[this](int32 Direction)
		{
			if (UGrimVaultGameUserSettings* S = Settings())
			{
				const float Step = UGrimVaultGameUserSettings::BrightnessStep;
				S->BrightnessOffset = FMath::RoundToInt(S->BrightnessOffset / Step + Direction) * Step;
				S->ClampCustomValues();
				ApplyVideo();
			}
		});
	AddButton(TEXT("Reset video settings to defaults"), [this]()
	{
		if (UGrimVaultGameUserSettings* S = Settings())
		{
			S->ResetVideoToDefaults();
			ApplyVideo();
		}
	});
	AddButton(TEXT("Back"), [this]() { Back(); });
}

void SGrimVaultPauseMenu::AddVolumeRow(const TCHAR* Label, float UGrimVaultGameUserSettings::* Member, bool bPreview)
{
	const auto Read = [Member]() { return Settings() ? Settings()->*Member : 0.0f; };
	AddStepper(Label,
		[Read]() { return FString::Printf(TEXT("%d %%"), FMath::RoundToInt(Read() * 100.0f)); },
		[this, Member, bPreview](int32 Direction)
		{
			UGrimVaultGameUserSettings* User = Settings();
			if (!User)
			{
				return;
			}
			User->*Member = FMath::Clamp(FMath::RoundToInt(User->*Member / VolumeStep + Direction) * VolumeStep, 0.0f, 1.0f);
			User->ApplyCustomSettings();
			bDirty = true;
			// Music is heard anyway; effects need a sample, but not one per key repeat.
			const float Now = static_cast<float>(FPlatformTime::Seconds() - GStartTime);
			if (bPreview && Controller.IsValid() && Now - LastPreviewTime > 0.15f)
			{
				LastPreviewTime = Now;
				GrimVaultAudio::Play2D(Controller.Get(), EGrimVaultSound::UIEquip);
			}
		},
		true, Read);
}

void SGrimVaultPauseMenu::BuildAudio()
{
	AddVolumeRow(TEXT("Master volume"), &UGrimVaultGameUserSettings::MasterVolume, true);
	AddVolumeRow(TEXT("Music"), &UGrimVaultGameUserSettings::MusicVolume, false);
	AddVolumeRow(TEXT("Effects"), &UGrimVaultGameUserSettings::EffectsVolume, true);
	AddButton(TEXT("Back"), [this]() { Back(); });
}

void SGrimVaultPauseMenu::BuildControls()
{
	static const TCHAR* Bindings[][3] = {
		{ TEXT("Move"), TEXT("W A S D"), TEXT("Left stick") },
		{ TEXT("Aim"), TEXT("Mouse"), TEXT("Right stick") },
		{ TEXT("Sword attack"), TEXT("Left button"), TEXT("X") },
		{ TEXT("Elemental strike"), TEXT("1"), TEXT("RT") },
		{ TEXT("Roll dodge"), TEXT("Right button"), TEXT("B") },
		{ TEXT("Camera zoom"), TEXT("Mouse wheel"), TEXT("D-pad up / down") },
		{ TEXT("Fly mode"), TEXT("F"), TEXT("Y") },
		{ TEXT("Fly up / down"), TEXT("E / Q"), TEXT("D-pad right / left") },
		{ TEXT("Map overview"), TEXT("M"), TEXT("View") },
		{ TEXT("Character / equipment"), TEXT("C / I"), TEXT("Pause menu, LB / RB") },
		{ TEXT("Restart level"), TEXT("R"), TEXT("Pause menu") },
		{ TEXT("Pause menu"), TEXT("Esc"), TEXT("Start") },
		{ TEXT("Developer console"), TEXT("~"), TEXT("-") },
	};
	AddHeading(TEXT("ACTION  -  KEYBOARD / MOUSE  -  GAMEPAD"));
	for (const auto& Binding : Bindings)
	{
		AddRow(SGrimVaultMenuRow::FArguments()
			.Label(FText::FromString(Binding[0]))
			.Value(FText::FromString(Binding[1]))
			.SecondValue(FText::FromString(Binding[2]))
			.OnNeighbour(this, &SGrimVaultPauseMenu::FindNeighbour));
	}
	AddButton(TEXT("Back"), [this]() { Back(); });
}

void SGrimVaultPauseMenu::BuildGameplay()
{
	AddToggle(TEXT("FPS counter"), &UGrimVaultGameUserSettings::bShowFps, false);
	AddToggle(TEXT("Damage numbers"), &UGrimVaultGameUserSettings::bShowDamageNumbers, false);
	AddToggle(TEXT("Enemy health bars"), &UGrimVaultGameUserSettings::bShowEnemyHealthBars, false);
	AddToggle(TEXT("Minimap"), &UGrimVaultGameUserSettings::bShowMinimap, false);
	AddToggle(TEXT("Health and mana numbers"), &UGrimVaultGameUserSettings::bShowOrbNumbers, false);
	AddButton(TEXT("Back"), [this]() { Back(); });
}

void SGrimVaultPauseMenu::BuildDialog()
{
	const auto AddText = [this](const TAttribute<FText>& Text)
	{
		List->AddSlot().Padding(0.0f, 60.0f, 6.0f, 24.0f).HAlign(HAlign_Center)
		[
			SNew(STextBlock)
			.Text(Text)
			.Justification(ETextJustify::Center)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 15))
		];
	};

	switch (Dialog)
	{
	case EDialog::Restart:
		AddText(FText::FromString(TEXT("Restart the level?\nEnemies and orbs respawn. Your level and items are kept.")));
		AddButton(TEXT("Restart"), [this]()
		{
			AGrimVaultPlayerController* Owner = Controller.Get();
			if (!Owner)
			{
				return;
			}
			// Unpause first: the rebuild spawns and moves actors.
			Owner->ClosePauseMenu();
			if (UWorld* World = Owner->GetWorld())
			{
				if (AGrimVaultGameModeBase* Mode = World->GetAuthGameMode<AGrimVaultGameModeBase>())
				{
					Mode->RebuildDungeon(Owner->GetPawn());
				}
			}
		});
		AddButton(TEXT("Cancel"), [this]() { Back(); });
		break;

	case EDialog::Quit:
		AddText(FText::FromString(TEXT("Quit the game?\nProgress of this run is not saved.")));
		AddButton(TEXT("Quit"), [this]()
		{
			SaveIfDirty();
			if (AGrimVaultPlayerController* Owner = Controller.Get())
			{
				UKismetSystemLibrary::QuitGame(Owner, Owner, EQuitPreference::Quit, false);
			}
		});
		AddButton(TEXT("Cancel"), [this]() { Back(); });
		break;

	case EDialog::KeepDisplay:
		AddText(TAttribute<FText>::CreateLambda([this]()
		{
			const int32 Left = FMath::Max(0, FMath::CeilToInt(DisplayDeadline - FPlatformTime::Seconds()));
			return FText::FromString(FString::Printf(TEXT("Keep these display settings?\nReverting in %d s."), Left));
		}));
		AddButton(TEXT("Keep"), [this]() { KeepDisplay(); });
		AddButton(TEXT("Revert"), [this]() { RevertDisplay(); });
		break;

	default:
		break;
	}
}

// ---- Settings ----------------------------------------------------------------------------------

void SGrimVaultPauseMenu::ApplyVideo()
{
	UGrimVaultGameUserSettings* User = Settings();
	if (!User)
	{
		return;
	}
	bDirty = true;
	User->ApplyNonResolutionSettings();
	const UWorld* World = Controller.IsValid() ? Controller->GetWorld() : nullptr;
	if (AGrimVaultGameModeBase* Mode = World ? World->GetAuthGameMode<AGrimVaultGameModeBase>() : nullptr)
	{
		Mode->ApplyUserVideoSettings();
	}
}

void SGrimVaultPauseMenu::SaveIfDirty()
{
	UGrimVaultGameUserSettings* User = Settings();
	if (bDirty && User)
	{
		User->SaveSettings();
		bDirty = false;
	}
}

void SGrimVaultPauseMenu::LoadPendingDisplay()
{
	// The real window: Alt+Enter and F11 change it behind the menu's back.
	PendingWindowMode = GSystemResolution.WindowMode;
	PendingResolution = FIntPoint(GSystemResolution.ResX, GSystemResolution.ResY);
}

TArray<FIntPoint> SGrimVaultPauseMenu::GetResolutions() const
{
	TArray<FIntPoint> Resolutions;
	if (PendingWindowMode == EWindowMode::Fullscreen)
	{
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	}
	else
	{
		UKismetSystemLibrary::GetConvenientWindowedResolutions(Resolutions);
	}
	Resolutions.AddUnique(PendingResolution);
	Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		return A.X != B.X ? A.X < B.X : A.Y < B.Y;
	});
	return Resolutions;
}

void SGrimVaultPauseMenu::ApplyDisplay()
{
	UGrimVaultGameUserSettings* User = Settings();
	const FIntPoint Current(GSystemResolution.ResX, GSystemResolution.ResY);
	if (!User || (PendingWindowMode == GSystemResolution.WindowMode && PendingResolution == Current))
	{
		return;
	}
	PreviousWindowMode = GSystemResolution.WindowMode;
	PreviousResolution = Current;
	User->SetFullscreenMode(PendingWindowMode);
	User->SetScreenResolution(PendingResolution);
	User->ApplyResolutionSettings(false);

	DisplayDeadline = FPlatformTime::Seconds() + DisplayConfirmSeconds;
	ShowDialog(EDialog::KeepDisplay);
	RegisterActiveTimer(0.1f, FWidgetActiveTimerDelegate::CreateSP(this, &SGrimVaultPauseMenu::TickDisplayCountdown));
}

EActiveTimerReturnType SGrimVaultPauseMenu::TickDisplayCountdown(double CurrentTime, float DeltaTime)
{
	if (Dialog != EDialog::KeepDisplay)
	{
		return EActiveTimerReturnType::Stop;
	}
	if (FPlatformTime::Seconds() >= DisplayDeadline)
	{
		RevertDisplay();
		return EActiveTimerReturnType::Stop;
	}
	return EActiveTimerReturnType::Continue;
}

void SGrimVaultPauseMenu::KeepDisplay()
{
	if (UGrimVaultGameUserSettings* User = Settings())
	{
		User->ConfirmVideoMode();
		User->SaveSettings();
		bDirty = false;
	}
	ShowDialog(EDialog::None);
}

void SGrimVaultPauseMenu::RevertDisplay()
{
	if (UGrimVaultGameUserSettings* User = Settings())
	{
		User->SetFullscreenMode(PreviousWindowMode);
		User->SetScreenResolution(PreviousResolution);
		User->ConfirmVideoMode();
		User->ApplyResolutionSettings(false);
		User->SaveSettings();
		bDirty = false;
		PendingWindowMode = PreviousWindowMode;
		PendingResolution = PreviousResolution;
	}
	ShowDialog(EDialog::None);
}

#if !UE_BUILD_SHIPPING
double SGrimVaultPauseMenu::RunTestStep(const FString& Step)
{
	Dialog = EDialog::None;
	if (Step == TEXT("Graphics") || Step == TEXT("GraphicsBottom"))
	{
		ShowPage(EGrimVaultMenuPage::Graphics);
		if (Step == TEXT("GraphicsBottom"))
		{
			FocusRow(Rows.Num() - 1);
		}
	}
	else if (Step == TEXT("Audio")) { ShowPage(EGrimVaultMenuPage::Audio); }
	else if (Step == TEXT("Controls")) { ShowPage(EGrimVaultMenuPage::Controls); }
	else if (Step == TEXT("Gameplay")) { ShowPage(EGrimVaultMenuPage::Gameplay); }
	else if (Step == TEXT("Restart")) { ShowPage(EGrimVaultMenuPage::Root); ShowDialog(EDialog::Restart); }
	else if (Step == TEXT("AudioTest"))
	{
		// Music row, ten steps down: 50 %.
		ShowPage(EGrimVaultMenuPage::Audio);
		if (UGrimVaultGameUserSettings* User = Settings())
		{
			User->MusicVolume = 0.5f;
			User->MasterVolume = 0.8f;
			User->ApplyCustomSettings();
		}
	}
	else if (Step == TEXT("DisplayApply") || Step == TEXT("DisplayRevert"))
	{
		ShowPage(EGrimVaultMenuPage::Graphics);
		PendingWindowMode = EWindowMode::Windowed;
		PendingResolution = FIntPoint(1024, 576);
		ApplyDisplay();
		// The revert step waits out the countdown.
		return Step == TEXT("DisplayRevert") ? DisplayConfirmSeconds + 4.0 : 3.0;
	}
	else { ShowPage(EGrimVaultMenuPage::Root); }
	return 2.0;
}

FString SGrimVaultPauseMenu::DescribeTestState() const
{
	const UGrimVaultGameUserSettings* User = Settings();
	const auto CVar = [](const TCHAR* Name)
	{
		const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
		return Variable ? Variable->GetFloat() : -1.0f;
	};
	return FString::Printf(TEXT("hwrt=%.0f screenpct=%.0f page=%d dialog=%d rows=%d focused=%d window=%dx%d mode=%d saved=%dx%d preset=%d scale=%.0f master=%.2f"),
		CVar(TEXT("r.Lumen.HardwareRayTracing")), CVar(TEXT("r.ScreenPercentage")), static_cast<int32>(Page), static_cast<int32>(Dialog), Rows.Num(), GetFocusedRow(),
		GSystemResolution.ResX, GSystemResolution.ResY, static_cast<int32>(GSystemResolution.WindowMode),
		User ? User->GetScreenResolution().X : 0, User ? User->GetScreenResolution().Y : 0,
		User ? User->GetQualityPreset() : -2, User ? User->GetRenderScale() : -1.0f,
		User ? User->MasterVolume : -1.0f);
}
#endif
