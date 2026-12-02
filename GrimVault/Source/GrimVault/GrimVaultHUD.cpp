// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultHUD.h"

#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "DungeonLevelActor.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultEnemy.h"
#include "GrimVaultEnemyAIComponent.h"
#include "GrimVaultGameUserSettings.h"
#include "GrimVaultPit.h"
#include "GrimVaultPlayerController.h"
#include "GrimVaultStatsComponent.h"
#include "GrimVaultStairs.h"
#include "GrimVaultTorch.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "RenderUtils.h"
#include "TextureResource.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** Bone (#B8A98A) from the Cathedral art bible: frame, hero dot and text. */
	const FLinearColor Bone = FColor(0xB8, 0xA9, 0x8A);
	const FLinearColor TarnishedGold = FColor(0x7A, 0x62, 0x30);
	const FLinearColor HellfireEmber = FColor(0xC0, 0x30, 0x0A);
	const FLinearColor DriedBlood = FColor(0x5A, 0x0E, 0x0E);
	const FLinearColor ArcaneBlue = FColor(0x4A, 0x88, 0xE8);
	const FLinearColor PanelColor(0.0f, 0.0f, 0.0f, 0.55f);
	const FLinearColor TooltipBg(0.045f, 0.038f, 0.055f, 0.90f);

	/** Matches the inner orb aperture normalized against the 1024 px frame canvas (516 / 1024). */
	constexpr float OrbApertureRatio = 516.0f / 1024.0f;
	constexpr int32 SkillSlotCount = 5;

	/** Floating damage numbers: seconds on screen after the last hit, and rise in pixels at 1080p. */
	constexpr double DamageNumberLifetime = 0.9;
	constexpr float DamageNumberRise = 60.0f;
	/** HeroDot ticks closer than this are summed (above the lava pool's 0.35 s tick)... */
	constexpr double DotMergeWindow = 0.45;
	/** ...for at most this long, then a new number starts. */
	constexpr double DotMergeMaxAge = 1.0;
	constexpr int32 MaxDamageNumbers = 64;

	/** Minimap colour of a tile; transparent for tiles not drawn. */
	FLinearColor TileColor(FName Tile)
	{
		static const FName Floor(TEXT("floor")), Wall(TEXT("wall")), Door(TEXT("door")),
			StairsUp(TEXT("stairs_up")), StairsDown(TEXT("stairs_down")), Water(TEXT("water"));
		if (Tile == Floor) return FColor(0x3A, 0x34, 0x2E, 0xE0);
		if (Tile == Wall) return FColor(0x9A, 0x92, 0x84, 0xF0);
		if (Tile == Door) return FColor(0x8A, 0x55, 0x2C, 0xF0);
		if (Tile == StairsUp) return FColor(0x4C, 0xA0, 0x5A, 0xFF);
		if (Tile == StairsDown) return FColor(0xC0, 0x30, 0x0A, 0xFF);
		if (Tile == Water) return FColor(0x1C, 0x30, 0x58, 0xE0);
		return FLinearColor::Transparent;
	}

	/** Candle Amber (#E89A3C). */
	const FLinearColor TorchColor = FColor(0xE8, 0x9A, 0x3C);

	void DrawTextureTile(UCanvas* Canvas, UTexture2D* Tex, const FVector2D& Pos, const FVector2D& Size,
		const FLinearColor& Tint = FLinearColor::White)
	{
		if (!Canvas || !Tex || !Tex->GetResource())
		{
			return;
		}
		FCanvasTileItem Tile(Pos, Tex->GetResource(), Size, Tint);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	}
}

AGrimVaultHUD::AGrimVaultHUD()
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> HealthMat(TEXT("/Game/UI/Materials/MI_UI_HealthOrb.MI_UI_HealthOrb"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ManaMat(TEXT("/Game/UI/Materials/MI_UI_ManaOrb.MI_UI_ManaOrb"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> HealthFrame(TEXT("/Game/UI/Textures/T_UI_HealthOrbFrame.T_UI_HealthOrbFrame"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> ManaFrame(TEXT("/Game/UI/Textures/T_UI_ManaOrbFrame.T_UI_ManaOrbFrame"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> BarFrame(TEXT("/Game/UI/Textures/T_UI_SkillBarFrame.T_UI_SkillBarFrame"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> SlotEmpty(TEXT("/Game/UI/Textures/T_UI_SkillSlotEmpty.T_UI_SkillSlotEmpty"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> SwordAttackIcon(TEXT("/Game/UI/Textures/T_UI_Skill_SwordAttack.T_UI_Skill_SwordAttack"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> RollDodgeIcon(TEXT("/Game/UI/Textures/T_UI_Skill_RollDodge.T_UI_Skill_RollDodge"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> GlassOverlay(TEXT("/Game/UI/Textures/T_UI_OrbGlassOverlay.T_UI_OrbGlassOverlay"));

	HealthOrbMaterial = HealthMat.Object;
	ManaOrbMaterial = ManaMat.Object;
	HealthOrbFrameTex = HealthFrame.Object;
	ManaOrbFrameTex = ManaFrame.Object;
	SkillBarFrameTex = BarFrame.Object;
	SkillSlotEmptyTex = SlotEmpty.Object;
	SkillSwordAttackTex = SwordAttackIcon.Object;
	SkillRollDodgeTex = RollDodgeIcon.Object;
	OrbGlassOverlayTex = GlassOverlay.Object;
}

void AGrimVaultHUD::BeginPlay()
{
	Super::BeginPlay();

	if (HealthOrbMaterial)
	{
		HealthOrbMID = UMaterialInstanceDynamic::Create(HealthOrbMaterial, this);
	}
	if (ManaOrbMaterial)
	{
		ManaOrbMID = UMaterialInstanceDynamic::Create(ManaOrbMaterial, this);
	}
	DockChainTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Textures/T_UI_DockChain.T_UI_DockChain"));
	SkillElementalStrikeTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Textures/T_UI_Skill_ElementalStrike.T_UI_Skill_ElementalStrike"));
}

AGrimVaultHUD::FActionBarLayout AGrimVaultHUD::ComputeActionBarLayout(float ViewportW, float ViewportH) const
{
	FActionBarLayout L;
	L.Scale = FMath::Max(0.5f, ViewportH / 1080.0f);
	L.OrbSize = 144.0f * L.Scale;
	L.FrameSize = L.OrbSize / OrbApertureRatio;
	L.SlotSize = 60.0f * L.Scale;
	L.SlotGap = 9.0f * L.Scale;
	L.MouseSlotSize = 64.0f * L.Scale;

	const float TotalSlotsW = SkillSlotCount * L.SlotSize + (SkillSlotCount - 1) * L.SlotGap;
	L.BarWidth = TotalSlotsW / 0.72f;
	L.BarHeight = L.BarWidth * (512.0f / 1408.0f);

	const float CenterX = ViewportW * 0.5f;
	L.BarPos = FVector2D(CenterX - L.BarWidth * 0.5f, ViewportH - 8.0f * L.Scale - L.BarHeight);
	L.SlotsOrigin = FVector2D(CenterX - TotalSlotsW * 0.5f, L.BarPos.Y + L.BarHeight * 0.47f);

	const float MouseSlotY = L.SlotsOrigin.Y + L.SlotSize * 0.5f - L.MouseSlotSize * 0.5f;
	L.LeftMouseSlotPos = FVector2D(L.BarPos.X + 0.03f * L.BarWidth - 6.0f * L.Scale - L.MouseSlotSize, MouseSlotY);
	L.RightMouseSlotPos = FVector2D(L.BarPos.X + 0.97f * L.BarWidth + 6.0f * L.Scale, MouseSlotY);

	// Push orbs out toward the bottom corners to keep both isometric combat diagonals visible,
	// while ensuring frames stay clear of the LMB/RMB slots on narrow viewports.
	const float EdgeMargin = L.FrameSize * 0.5f + 16.0f * L.Scale;
	const float MaxFromBar = 560.0f * L.Scale;
	const float MinFromBar = FMath::Max(L.OrbSize * 0.72f, L.FrameSize * 0.42f + L.MouseSlotSize + 12.0f * L.Scale);
	const float DesiredHealthX = FMath::Clamp(EdgeMargin, L.BarPos.X - MaxFromBar, L.BarPos.X - MinFromBar);
	const float DesiredManaX = FMath::Clamp(ViewportW - EdgeMargin, L.BarPos.X + L.BarWidth + MinFromBar, L.BarPos.X + L.BarWidth + MaxFromBar);
	const float OrbCenterY = ViewportH - 8.0f * L.Scale - L.FrameSize * 0.5f;
	L.HealthCenter = FVector2D(DesiredHealthX, OrbCenterY);
	L.ManaCenter = FVector2D(DesiredManaX, OrbCenterY);

	const float ChainH = 34.0f * L.Scale;
	const float ChainY = ViewportH - 76.0f * L.Scale;
	const float LeftX0 = L.HealthCenter.X + L.OrbSize * 0.30f;
	const float LeftX1 = L.LeftMouseSlotPos.X;
	L.LeftChainPos = FVector2D(LeftX0, ChainY);
	L.LeftChainSize = FVector2D(FMath::Max(0.0f, LeftX1 - LeftX0), ChainH);

	const float RightX0 = L.RightMouseSlotPos.X + L.MouseSlotSize;
	const float RightX1 = L.ManaCenter.X - L.OrbSize * 0.30f;
	L.RightChainPos = FVector2D(RightX0, ChainY);
	L.RightChainSize = FVector2D(FMath::Max(0.0f, RightX1 - RightX0), ChainH);
	return L;
}

void AGrimVaultHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}
	const float Scale = Canvas->ClipY / 1080.0f;
	const UGrimVaultGameUserSettings* User = UGrimVaultGameUserSettings::Get();
	if (!User || User->bShowEnemyHealthBars)
	{
		DrawEnemyHealthBars(Scale);
	}
	if (!User || User->bShowDamageNumbers)
	{
		DrawDamageNumbers(Scale);
	}
	else
	{
		DamageNumbers.Reset();
	}
	if (!User || User->bShowFps)
	{
		DrawFps(Scale);
	}
	// Also when hidden: it keeps track of the explored cells.
	DrawMinimap(Scale);
	DrawActionBar(Scale);
	DrawExperienceBar(Scale);
	DrawDeathOverlay(Scale);
}

void AGrimVaultHUD::DrawDeathOverlay(float Scale)
{
	const AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetOwningPawn());
	if (!Hero || Hero->IsAlive())
	{
		return;
	}

	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;
	DrawRect(FLinearColor(0.02f, 0.01f, 0.02f, 0.52f), 0.0f, 0.0f, W, H);

	if (UFont* TitleFont = GEngine ? GEngine->GetLargeFont() : nullptr)
	{
		const FString Title = TEXT("YOU DIED");
		const float TitleScale = FMath::Max(1.8f, Scale * 2.6f);
		float TW = 0.0f;
		float TH = 0.0f;
		Canvas->TextSize(TitleFont, Title, TW, TH, TitleScale, TitleScale);
		FCanvasTextItem TitleItem(FVector2D((W - TW) * 0.5f, H * 0.38f - TH * 0.5f),
			FText::FromString(Title), TitleFont, FLinearColor(0.82f, 0.14f, 0.06f, 1.0f));
		TitleItem.Scale = FVector2D(TitleScale);
		TitleItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(TitleItem);
	}

	if (UFont* SubFont = GEngine ? GEngine->GetMediumFont() : nullptr)
	{
		const FString Hint = TEXT("Press R to restart  -  Esc / Start for menu");
		const float HintScale = FMath::Max(1.0f, Scale * 1.25f);
		float HW = 0.0f;
		float HH = 0.0f;
		Canvas->TextSize(SubFont, Hint, HW, HH, HintScale, HintScale);
		FCanvasTextItem HintItem(FVector2D((W - HW) * 0.5f, H * 0.45f),
			FText::FromString(Hint), SubFont, Bone);
		HintItem.Scale = FVector2D(HintScale);
		HintItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(HintItem);
	}
}

void AGrimVaultHUD::DrawEnemyHealthBars(float Scale)
{
	UWorld* World = GetWorld();
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (!World || !Canvas)
	{
		return;
	}

	const APawn* Hero = GetOwningPawn();
	const FVector HeroLoc = Hero ? Hero->GetActorLocation() : FVector::ZeroVector;

	const float BarW = 128.0f * Scale;
	const float BarH = 10.0f * Scale;
	const float Border = FMath::Max(1.0f, 1.5f * Scale);
	const float TextScale = FMath::Max(0.85f, Scale * 0.9f);
	const FLinearColor BarFill(0.75f, 0.12f, 0.08f, 0.95f);

	for (TActorIterator<AGrimVaultEnemy> It(World); It; ++It)
	{
		const AGrimVaultEnemy* Enemy = *It;
		if (!Enemy || Enemy->IsDead())
		{
			continue;
		}

		const float HalfHeight = Enemy->GetCapsuleComponent() ? Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 195.0f;
		const FVector HeadProj = Canvas->Project(Enemy->GetActorLocation() + FVector(0.0, 0.0, HalfHeight + 45.0f));
		if (HeadProj.Z <= 0.0f || HeadProj.X < -BarW || HeadProj.X > Canvas->ClipX + BarW || HeadProj.Y < 0.0f || HeadProj.Y > Canvas->ClipY)
		{
			continue;
		}

		const bool bDamaged = Enemy->GetHealth() < Enemy->GetMaxHealth();
		const UGrimVaultEnemyAIComponent* AI = Enemy->GetAIComponent();
		const bool bEngaged = AI && (AI->GetState() == EGrimVaultEnemyState::Chasing || AI->GetState() == EGrimVaultEnemyState::Attacking)
			&& Hero && FVector::Dist2D(HeroLoc, Enemy->GetActorLocation()) <= 1200.0;

		if (!bDamaged && !bEngaged)
		{
			continue;
		}

		const float Left = static_cast<float>(HeadProj.X) - BarW * 0.5f;
		const float Top = static_cast<float>(HeadProj.Y) - BarH;
		const float FillPct = Enemy->GetHealthPercent();

		DrawRect(TooltipBg, Left, Top, BarW, BarH);
		if (FillPct > 0.0f)
		{
			DrawRect(BarFill, Left, Top, BarW * FillPct, BarH);
		}
		DrawRect(TarnishedGold, Left - Border, Top - Border, BarW + 2.0f * Border, Border);
		DrawRect(TarnishedGold, Left - Border, Top + BarH, BarW + 2.0f * Border, Border);
		DrawRect(TarnishedGold, Left - Border, Top, Border, BarH);
		DrawRect(TarnishedGold, Left + BarW, Top, Border, BarH);

		if (Font)
		{
			const FString Label = FString::Printf(TEXT("%s  %d / %d"),
				*Enemy->GetDisplayName().ToString(),
				FMath::CeilToInt(Enemy->GetHealth()),
				FMath::RoundToInt(Enemy->GetMaxHealth()));
			float TextW = 0.0f;
			float TextH = 0.0f;
			Canvas->TextSize(Font, Label, TextW, TextH, TextScale, TextScale);
			FCanvasTextItem TextItem(
				FVector2D(static_cast<float>(HeadProj.X) - TextW * 0.5f, Top - TextH - 3.0f * Scale),
				FText::FromString(Label),
				Font,
				Bone);
			TextItem.Scale = FVector2D(TextScale);
			TextItem.EnableShadow(FLinearColor::Black);
			Canvas->DrawItem(TextItem);
		}
	}
}

void AGrimVaultHUD::AddDamageNumber(const UObject* WorldContext, const FVector& Anchor, float Amount,
	EGrimVaultDamageNumber Kind, const AActor* Target)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	AGrimVaultHUD* Hud = Player ? Player->GetHUD<AGrimVaultHUD>() : nullptr;
	if (!Hud || Amount <= 0.0f)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();

	if (Kind == EGrimVaultDamageNumber::HeroDot)
	{
		for (FDamageNumber& Number : Hud->DamageNumbers)
		{
			if (Number.Kind == Kind && Number.Target.Get() == Target
				&& Now - Number.UpdatedTime < DotMergeWindow && Now - Number.CreatedTime < DotMergeMaxAge)
			{
				Number.Amount += Amount;
				Number.UpdatedTime = Now;
				Number.Anchor = Anchor;
				return;
			}
		}
	}

	if (Hud->DamageNumbers.Num() >= MaxDamageNumbers)
	{
		Hud->DamageNumbers.RemoveAt(0);
	}
	FDamageNumber& Number = Hud->DamageNumbers.AddDefaulted_GetRef();
	Number.Anchor = Anchor;
	Number.Target = Target;
	Number.CreatedTime = Now;
	Number.UpdatedTime = Now;
	Number.Amount = Amount;
	Number.JitterX = FMath::FRandRange(-28.0f, 28.0f);
	Number.Kind = Kind;
}

void AGrimVaultHUD::DrawDamageNumbers(float Scale)
{
	const UWorld* World = GetWorld();
	UFont* Font = GEngine ? GEngine->GetLargeFont() : nullptr;
	if (!World || !Font || !Canvas)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	DamageNumbers.RemoveAll([Now](const FDamageNumber& Number)
	{
		return Now - Number.UpdatedTime >= DamageNumberLifetime;
	});

	for (const FDamageNumber& Number : DamageNumbers)
	{
		const FVector Proj = Canvas->Project(Number.Anchor);
		if (Proj.Z <= 0.0f)
		{
			continue;
		}

		const float Age = static_cast<float>(Now - Number.CreatedTime);
		// Rise eases out from the first hit; the fade over the last third restarts with every merged tick.
		const float RiseT = FMath::Clamp(Age / static_cast<float>(DamageNumberLifetime), 0.0f, 1.0f);
		const float IdleT = static_cast<float>((Now - Number.UpdatedTime) / DamageNumberLifetime);
		const float Alpha = FMath::Clamp((1.0f - IdleT) * 3.0f, 0.0f, 1.0f);

		FLinearColor Color(0.95f, 0.91f, 0.82f);
		float TextScale = FMath::Max(1.6f, Scale * 2.3f);
		// Enemy numbers start above the health bar's name label.
		float Lift = 30.0f * Scale;
		bool bCrit = false;
		switch (Number.Kind)
		{
		case EGrimVaultDamageNumber::EnemyCrit:
			bCrit = true;
			Color = FLinearColor(1.0f, 0.48f, 0.04f);
			// Starts oversized and settles quickly.
			TextScale *= 1.25f + 0.3f * FMath::Max(0.0f, 1.0f - Age / 0.15f);
			break;
		case EGrimVaultDamageNumber::EnemyLightning:
			Color = FLinearColor(0.42f, 0.86f, 1.0f);
			break;
		case EGrimVaultDamageNumber::EnemyLightningCrit:
			bCrit = true;
			Color = FLinearColor(0.68f, 0.96f, 1.0f);
			TextScale *= 1.25f + 0.3f * FMath::Max(0.0f, 1.0f - Age / 0.15f);
			break;
		case EGrimVaultDamageNumber::HeroHit:
		case EGrimVaultDamageNumber::HeroDot:
			Color = FLinearColor(1.0f, 0.07f, 0.04f);
			Lift = 0.0f;
			break;
		default:
			break;
		}
		Color.A = Alpha;

		const FString Value = FString::Printf(TEXT("%d%s"),
			FMath::Max(1, FMath::RoundToInt(Number.Amount)), bCrit ? TEXT("!") : TEXT(""));
		float TextW = 0.0f;
		float TextH = 0.0f;
		Canvas->TextSize(Font, Value, TextW, TextH, TextScale, TextScale);

		const float Rise = DamageNumberRise * Scale * (1.0f - FMath::Square(1.0f - RiseT));
		FCanvasTextItem Item(
			FVector2D(static_cast<float>(Proj.X) + Number.JitterX * Scale - TextW * 0.5f,
				static_cast<float>(Proj.Y) - Lift - Rise - TextH),
			FText::FromString(Value), Font, Color);
		Item.Scale = FVector2D(TextScale);
		Item.EnableShadow(FLinearColor(0.0f, 0.0f, 0.0f, Alpha), FVector2D(2.0, 2.0));
		Canvas->DrawItem(Item);
	}
}

void AGrimVaultHUD::DrawMouseSlot(const FVector2D& Pos, float Size, float Scale, UTexture2D* Icon,
	const FString& FallbackText, const FString& KeyLabel, bool bActive, float CooldownFrac)
{
	const FVector2D SlotSizeVec(Size, Size);
	const float FrameBorder = FMath::Max(1.0f, 1.5f * Scale);
	DrawRect(PanelColor, Pos.X, Pos.Y, Size, Size);
	DrawRect(TarnishedGold, Pos.X - FrameBorder, Pos.Y - FrameBorder, Size + 2.0f * FrameBorder, FrameBorder);
	DrawRect(TarnishedGold, Pos.X - FrameBorder, Pos.Y + Size, Size + 2.0f * FrameBorder, FrameBorder);
	DrawRect(TarnishedGold, Pos.X - FrameBorder, Pos.Y, FrameBorder, Size);
	DrawRect(TarnishedGold, Pos.X + Size, Pos.Y, FrameBorder, Size);

	DrawTextureTile(Canvas, SkillSlotEmptyTex, Pos, SlotSizeVec);

	if (Icon && Icon->GetResource())
	{
		const float IconInset = Size * 0.11f;
		const FVector2D IconPos(Pos.X + IconInset, Pos.Y + IconInset);
		const FVector2D IconSize(Size - IconInset * 2.0f, Size - IconInset * 2.0f);
		const FLinearColor IconTint = bActive ? FLinearColor(1.25f, 1.15f, 1.0f, 1.0f) : FLinearColor::White;
		DrawTextureTile(Canvas, Icon, IconPos, IconSize, IconTint);
	}
	else if (UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr)
	{
		const float TextScale = FMath::Max(0.8f, Scale * 0.9f);
		float TextW = 0.0f;
		float TextH = 0.0f;
		Canvas->TextSize(Font, FallbackText, TextW, TextH, TextScale, TextScale);
		FCanvasTextItem TextItem(
			FVector2D(Pos.X + (Size - TextW) * 0.5f, Pos.Y + (Size - TextH) * 0.5f),
			FText::FromString(FallbackText),
			Font,
			Bone);
		TextItem.Scale = FVector2D(TextScale);
		TextItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(TextItem);
	}

	const float ClampedCd = FMath::Clamp(CooldownFrac, 0.0f, 1.0f);
	if (ClampedCd > 0.0f)
	{
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f), Pos.X, Pos.Y, Size, Size * ClampedCd);
	}

	if (bActive)
	{
		const FLinearColor GlowRim(1.0f, 0.72f, 0.28f, 0.95f);
		DrawRect(GlowRim, Pos.X, Pos.Y, Size, FrameBorder);
		DrawRect(GlowRim, Pos.X, Pos.Y + Size - FrameBorder, Size, FrameBorder);
		DrawRect(GlowRim, Pos.X, Pos.Y, FrameBorder, Size);
		DrawRect(GlowRim, Pos.X + Size - FrameBorder, Pos.Y, FrameBorder, Size);
	}

	if (UFont* SlotFont = GEngine ? GEngine->GetSmallFont() : nullptr)
	{
		const float KeyScale = FMath::Max(0.8f, Scale * 0.85f);
		float KeyW = 0.0f;
		float KeyH = 0.0f;
		Canvas->TextSize(SlotFont, KeyLabel, KeyW, KeyH, KeyScale, KeyScale);
		const FVector2D KeyPos(Pos.X + 4.0f * Scale, Pos.Y + 3.0f * Scale);
		const float Pad = 2.0f * Scale;
		DrawRect(TooltipBg, KeyPos.X - Pad, KeyPos.Y - Pad * 0.5f, KeyW + Pad * 2.0f, KeyH + Pad);
		FCanvasTextItem KeyItem(KeyPos, FText::FromString(KeyLabel), SlotFont, FLinearColor(Bone.R, Bone.G, Bone.B, 0.95f));
		KeyItem.Scale = FVector2D(KeyScale);
		KeyItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(KeyItem);
	}
}

void AGrimVaultHUD::DrawActionBar(float Scale)
{
	const FActionBarLayout L = ComputeActionBarLayout(Canvas->ClipX, Canvas->ClipY);
	const AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetOwningPawn());
	const float HealthPct = Hero ? Hero->GetHealthPercent() : 1.0f;
	const float ManaPct = Hero ? Hero->GetManaPercent() : 1.0f;
	const float HealthCur = Hero ? Hero->GetHealth() : 100.0f;
	const float HealthMax = Hero ? Hero->GetMaxHealth() : 100.0f;
	const float ManaCur = Hero ? Hero->GetMana() : 100.0f;
	const float ManaMax = Hero ? Hero->GetMaxMana() : 100.0f;

	const float Delta = static_cast<float>(FApp::GetDeltaTime());
	HealthTrail = HealthPct > HealthTrail ? HealthPct : FMath::FInterpTo(HealthTrail, HealthPct, Delta, 2.2f);
	ManaTrail = ManaPct > ManaTrail ? ManaPct : FMath::FInterpTo(ManaTrail, ManaPct, Delta, 2.2f);

	const FVector2D HalfOrb(L.OrbSize * 0.5f, L.OrbSize * 0.5f);
	const FVector2D HalfFrame(L.FrameSize * 0.5f, L.FrameSize * 0.5f);
	const FVector2D OrbSizeVec(L.OrbSize, L.OrbSize);
	const FVector2D FrameSizeVec(L.FrameSize, L.FrameSize);

	// 0. Low-profile demonic chain rails behind the orbs, mouse slots, and altar bar
	if (DockChainTex && DockChainTex->GetResource())
	{
		auto DrawChain = [&](const FVector2D& Pos, const FVector2D& Size)
		{
			if (Size.X > 8.0f * L.Scale && Size.Y > 1.0f)
			{
				FCanvasTileItem ChainItem(Pos, DockChainTex->GetResource(), Size, FLinearColor::White);
				ChainItem.UV0 = FVector2D(0.0f, 0.0f);
				ChainItem.UV1 = FVector2D(Size.X / (Size.Y * 8.0f), 1.0f);
				ChainItem.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(ChainItem);
			}
		};
		DrawChain(L.LeftChainPos, L.LeftChainSize);
		DrawChain(L.RightChainPos, L.RightChainSize);
	}

	// 1. Left Health Orb + glass overlay + demonic skull/claw frame
	if (HealthOrbMID)
	{
		HealthOrbMID->SetScalarParameterValue(TEXT("FillPercent"), HealthPct);
		HealthOrbMID->SetScalarParameterValue(TEXT("TrailPercent"), HealthTrail);
		HealthOrbMID->SetScalarParameterValue(TEXT("PulseStrength"), HealthPct < 0.30f ? 1.0f : 0.18f);
		FCanvasTileItem OrbItem(L.HealthCenter - HalfOrb, HealthOrbMID->GetRenderProxy(), OrbSizeVec);
		OrbItem.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(OrbItem);
	}
	DrawTextureTile(Canvas, OrbGlassOverlayTex, L.HealthCenter - HalfOrb, OrbSizeVec);
	DrawTextureTile(Canvas, HealthOrbFrameTex, L.HealthCenter - HalfFrame, FrameSizeVec);

	// 2. Right Mana Orb + glass overlay + demonic wraith/rune frame
	if (ManaOrbMID)
	{
		ManaOrbMID->SetScalarParameterValue(TEXT("FillPercent"), ManaPct);
		ManaOrbMID->SetScalarParameterValue(TEXT("TrailPercent"), ManaTrail);
		ManaOrbMID->SetScalarParameterValue(TEXT("PulseStrength"), 0.15f);
		FCanvasTileItem OrbItem(L.ManaCenter - HalfOrb, ManaOrbMID->GetRenderProxy(), OrbSizeVec);
		OrbItem.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(OrbItem);
	}
	DrawTextureTile(Canvas, OrbGlassOverlayTex, L.ManaCenter - HalfOrb, OrbSizeVec);
	DrawTextureTile(Canvas, ManaOrbFrameTex, L.ManaCenter - HalfFrame, FrameSizeVec);

	// 3. Always-on HP and Mana numeric readouts over the lower portion of each orb
	const UGrimVaultGameUserSettings* User = UGrimVaultGameUserSettings::Get();
	UFont* OrbFont = GEngine && (!User || User->bShowOrbNumbers) ? GEngine->GetMediumFont() : nullptr;
	if (OrbFont)
	{
		const float NumScale = FMath::Max(0.9f, L.Scale);
		auto DrawOrbNumber = [&](const FVector2D& OrbCenter, float Cur, float Max)
		{
			const FString Label = FString::Printf(TEXT("%d / %d"), FMath::RoundToInt(Cur), FMath::RoundToInt(Max));
			float TextW = 0.0f;
			float TextH = 0.0f;
			Canvas->TextSize(OrbFont, Label, TextW, TextH, NumScale, NumScale);
			FCanvasTextItem TextItem(
				FVector2D(OrbCenter.X - TextW * 0.5f, OrbCenter.Y + L.OrbSize * 0.18f - TextH * 0.5f),
				FText::FromString(Label),
				OrbFont,
				Bone);
			TextItem.Scale = FVector2D(NumScale);
			TextItem.EnableShadow(FLinearColor::Black);
			Canvas->DrawItem(TextItem);
		};
		DrawOrbNumber(L.HealthCenter, HealthCur, HealthMax);
		DrawOrbNumber(L.ManaCenter, ManaCur, ManaMax);
	}

	// 4. Center desecrated altar bar
	DrawTextureTile(Canvas, SkillBarFrameTex, L.BarPos, FVector2D(L.BarWidth, L.BarHeight));

	// 5. Five skill slots with key labels "1".."5" (Slot 0 = Elemental Strike)
	UFont* SlotFont = GEngine ? GEngine->GetSmallFont() : nullptr;
	const float KeyScale = FMath::Max(0.85f, L.Scale * 0.95f);
	const AGrimVaultPlayerController* GrimController = Cast<AGrimVaultPlayerController>(GetOwningPlayerController());
	const bool bGamepad = GrimController && GrimController->IsUsingGamepad();
	const bool bElementalActive = Hero && Hero->IsElementalStriking();
	const bool bCanAffordElemental = Hero && Hero->CanAffordElementalStrike();
	bool bShowElementalTooltip = false;
	FVector2D ElementalSlotPos = FVector2D::ZeroVector;

	for (int32 Index = 0; Index < SkillSlotCount; ++Index)
	{
		const FVector2D SlotPos(L.SlotsOrigin.X + Index * (L.SlotSize + L.SlotGap), L.SlotsOrigin.Y);
		const FVector2D SlotSizeVec(L.SlotSize, L.SlotSize);
		DrawTextureTile(Canvas, SkillSlotEmptyTex, SlotPos, SlotSizeVec);

		static const TCHAR* const PadLabels[SkillSlotCount] = { TEXT("RT"), TEXT("RB"), TEXT("LT"), TEXT("LB"), TEXT("A") };
		const FString KeyString = bGamepad ? FString(PadLabels[Index]) : FString::FromInt(Index + 1);

		if (Index == 0)
		{
			ElementalSlotPos = SlotPos;
			const float IconInset = L.SlotSize * 0.09f;
			const FVector2D IconPos(SlotPos.X + IconInset, SlotPos.Y + IconInset);
			const FVector2D IconSize(L.SlotSize - IconInset * 2.0f, L.SlotSize - IconInset * 2.0f);
			const FLinearColor IconTint = bElementalActive
				? FLinearColor(1.25f, 1.35f, 1.5f, 1.0f)
				: (bCanAffordElemental ? FLinearColor::White : FLinearColor(0.38f, 0.42f, 0.52f, 0.85f));

			if (SkillElementalStrikeTex && SkillElementalStrikeTex->GetResource())
			{
				DrawTextureTile(Canvas, SkillElementalStrikeTex, IconPos, IconSize, IconTint);
			}
			else if (SlotFont)
			{
				const float TextScale = FMath::Max(0.75f, L.Scale * 0.85f);
				float TextW = 0.0f;
				float TextH = 0.0f;
				Canvas->TextSize(SlotFont, TEXT("ELM"), TextW, TextH, TextScale, TextScale);
				FCanvasTextItem FallbackItem(
					FVector2D(SlotPos.X + (L.SlotSize - TextW) * 0.5f, SlotPos.Y + (L.SlotSize - TextH) * 0.5f),
					FText::FromString(TEXT("ELM")), SlotFont, IconTint * Bone);
				FallbackItem.Scale = FVector2D(TextScale);
				FallbackItem.EnableShadow(FLinearColor::Black);
				Canvas->DrawItem(FallbackItem);
			}

			if (bElementalActive)
			{
				const float RimBorder = FMath::Max(1.0f, 2.0f * L.Scale);
				const FLinearColor LightningRim(0.35f, 0.82f, 1.0f, 0.95f);
				DrawRect(LightningRim, SlotPos.X, SlotPos.Y, L.SlotSize, RimBorder);
				DrawRect(LightningRim, SlotPos.X, SlotPos.Y + L.SlotSize - RimBorder, L.SlotSize, RimBorder);
				DrawRect(LightningRim, SlotPos.X, SlotPos.Y, RimBorder, L.SlotSize);
				DrawRect(LightningRim, SlotPos.X + L.SlotSize - RimBorder, SlotPos.Y, RimBorder, L.SlotSize);
			}

			if (SlotFont && Hero)
			{
				const FString CostLabel = FString::FromInt(FMath::RoundToInt(Hero->GetElementalStrikeManaCost()));
				const float CostScale = FMath::Max(0.78f, L.Scale * 0.85f);
				float CostW = 0.0f;
				float CostH = 0.0f;
				Canvas->TextSize(SlotFont, CostLabel, CostW, CostH, CostScale, CostScale);
				const FVector2D CostPos(SlotPos.X + L.SlotSize - CostW - 5.0f * L.Scale, SlotPos.Y + L.SlotSize - CostH - 3.0f * L.Scale);
				const float Pad = 2.0f * L.Scale;
				DrawRect(TooltipBg, CostPos.X - Pad, CostPos.Y - Pad * 0.5f, CostW + Pad * 2.0f, CostH + Pad);
				const FLinearColor CostColor = bCanAffordElemental ? ArcaneBlue : FLinearColor(0.75f, 0.25f, 0.22f, 1.0f);
				FCanvasTextItem CostItem(CostPos, FText::FromString(CostLabel), SlotFont, CostColor);
				CostItem.Scale = FVector2D(CostScale);
				CostItem.EnableShadow(FLinearColor::Black);
				Canvas->DrawItem(CostItem);
			}

			float MouseX = 0.0f;
			float MouseY = 0.0f;
			if (!bGamepad && Hero && PlayerOwner && PlayerOwner->GetMousePosition(MouseX, MouseY)
				&& MouseX >= SlotPos.X && MouseX <= SlotPos.X + L.SlotSize
				&& MouseY >= SlotPos.Y && MouseY <= SlotPos.Y + L.SlotSize)
			{
				bShowElementalTooltip = true;
			}
		}

		if (SlotFont)
		{
			const FVector2D KeyPos(SlotPos.X + 4.0f * L.Scale, SlotPos.Y + 3.0f * L.Scale);
			if (Index == 0)
			{
				float KeyW = 0.0f;
				float KeyH = 0.0f;
				Canvas->TextSize(SlotFont, KeyString, KeyW, KeyH, KeyScale, KeyScale);
				const float Pad = 2.0f * L.Scale;
				DrawRect(TooltipBg, KeyPos.X - Pad, KeyPos.Y - Pad * 0.5f, KeyW + Pad * 2.0f, KeyH + Pad);
			}
			FCanvasTextItem KeyLabel(
				KeyPos,
				FText::FromString(KeyString),
				SlotFont,
				FLinearColor(Bone.R, Bone.G, Bone.B, 0.95f));
			KeyLabel.Scale = FVector2D(KeyScale);
			KeyLabel.EnableShadow(FLinearColor::Black);
			Canvas->DrawItem(KeyLabel);
		}
	}

	// 6. LMB (Sword Attack) and RMB (Roll Dodge) slots flanking the bar
	const bool bAttacking = Hero && Hero->IsAttacking() && !Hero->IsElementalStriking();
	const bool bDodging = Hero && Hero->IsDodging();
	const float DodgeCdDur = Hero ? Hero->GetDodgeCooldownDuration() : 0.0f;
	const float DodgeCdFrac = (Hero && DodgeCdDur > 0.0f) ? (Hero->GetDodgeCooldownRemaining() / DodgeCdDur) : 0.0f;

	// Xbox prompts while the gamepad is in use: attack is X, roll is B.
	DrawMouseSlot(L.LeftMouseSlotPos, L.MouseSlotSize, L.Scale, SkillSwordAttackTex,
		TEXT("ATK"), bGamepad ? TEXT("X") : TEXT("LMB"), bAttacking, 0.0f);
	DrawMouseSlot(L.RightMouseSlotPos, L.MouseSlotSize, L.Scale, SkillRollDodgeTex,
		TEXT("ROLL"), bGamepad ? TEXT("B") : TEXT("RMB"), bDodging, DodgeCdFrac);

	if (bShowElementalTooltip && SlotFont && Hero)
	{
		const float TipScale = FMath::Max(0.85f, L.Scale * 0.95f);
		const FString Title = TEXT("Elemental Strike");
		const FString Details = FString::Printf(TEXT("Lightning Wave  |  Dmg: %d (%.0f%% Phys)  |  Mana: %d"),
			FMath::RoundToInt(Hero->GetElementalStrikeDamage()),
			Hero->GetElementalStrikeDamageMultiplier() * 100.0f,
			FMath::RoundToInt(Hero->GetElementalStrikeManaCost()));
		const FString FallbackNote = bCanAffordElemental ? FString() : TEXT("Not enough mana -> Sword Attack");

		float TitleW = 0.0f, TitleH = 0.0f;
		float DetailsW = 0.0f, DetailsH = 0.0f;
		float NoteW = 0.0f, NoteH = 0.0f;
		Canvas->TextSize(SlotFont, Title, TitleW, TitleH, TipScale, TipScale);
		Canvas->TextSize(SlotFont, Details, DetailsW, DetailsH, TipScale, TipScale);
		if (!FallbackNote.IsEmpty())
		{
			Canvas->TextSize(SlotFont, FallbackNote, NoteW, NoteH, TipScale, TipScale);
		}

		const float Pad = 8.0f * L.Scale;
		const float LineGap = 3.0f * L.Scale;
		const float BoxW = FMath::Max3(TitleW, DetailsW, NoteW) + Pad * 2.0f;
		const float BoxH = TitleH + LineGap + DetailsH + (!FallbackNote.IsEmpty() ? (LineGap + NoteH) : 0.0f) + Pad * 2.0f;
		const float BoxX = FMath::Clamp(ElementalSlotPos.X + (L.SlotSize - BoxW) * 0.5f, Pad, Canvas->ClipX - BoxW - Pad);
		const float BoxY = ElementalSlotPos.Y - BoxH - 10.0f * L.Scale;
		const float Border = FMath::Max(1.0f, 1.5f * L.Scale);

		DrawRect(TooltipBg, BoxX, BoxY, BoxW, BoxH);
		DrawRect(TarnishedGold, BoxX - Border, BoxY - Border, BoxW + 2.0f * Border, Border);
		DrawRect(TarnishedGold, BoxX - Border, BoxY + BoxH, BoxW + 2.0f * Border, Border);
		DrawRect(TarnishedGold, BoxX - Border, BoxY, Border, BoxH);
		DrawRect(TarnishedGold, BoxX + BoxW, BoxY, Border, BoxH);

		float CurY = BoxY + Pad;
		FCanvasTextItem TitleItem(FVector2D(BoxX + Pad, CurY), FText::FromString(Title), SlotFont, FLinearColor(0.42f, 0.86f, 1.0f));
		TitleItem.Scale = FVector2D(TipScale);
		TitleItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(TitleItem);
		CurY += TitleH + LineGap;

		FCanvasTextItem DetailsItem(FVector2D(BoxX + Pad, CurY), FText::FromString(Details), SlotFont, Bone);
		DetailsItem.Scale = FVector2D(TipScale);
		DetailsItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(DetailsItem);

		if (!FallbackNote.IsEmpty())
		{
			CurY += DetailsH + LineGap;
			FCanvasTextItem NoteItem(FVector2D(BoxX + Pad, CurY), FText::FromString(FallbackNote), SlotFont, FLinearColor(0.85f, 0.35f, 0.28f));
			NoteItem.Scale = FVector2D(TipScale);
			NoteItem.EnableShadow(FLinearColor::Black);
			Canvas->DrawItem(NoteItem);
		}
	}
}

void AGrimVaultHUD::DrawExperienceBar(float Scale)
{
	const AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetOwningPawn());
	const UGrimVaultStatsComponent* Stats = Hero ? Hero->GetStats() : nullptr;
	if (!Stats)
	{
		return;
	}

	const FActionBarLayout L = ComputeActionBarLayout(Canvas->ClipX, Canvas->ClipY);
	const float Border = FMath::Max(1.0f, 1.0f * L.Scale);
	const float BarH = FMath::Max(3.0f, 5.0f * L.Scale);
	// The action bar ends 8 px above the screen edge; the strip sits in that gap.
	const float Left = L.BarPos.X;
	const float Top = Canvas->ClipY - 2.0f * L.Scale - BarH;
	const float BarW = L.BarWidth;
	const float Pct = Stats->GetExperiencePercent();

	const FLinearColor ExperienceFill(0.62f, 0.45f, 0.14f, 0.95f);
	DrawRect(FLinearColor(0.02f, 0.015f, 0.02f, 0.85f), Left, Top, BarW, BarH);
	if (Pct > 0.0f)
	{
		DrawRect(ExperienceFill, Left, Top, BarW * Pct, BarH);
	}
	// Tenths, to read the progress at a glance.
	for (int32 Tick = 1; Tick < 10; ++Tick)
	{
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.55f), Left + BarW * Tick * 0.1f - 0.5f, Top, 1.0f, BarH);
	}
	DrawRect(TarnishedGold, Left - Border, Top - Border, BarW + 2.0f * Border, Border);
	DrawRect(TarnishedGold, Left - Border, Top + BarH, BarW + 2.0f * Border, Border);
	DrawRect(TarnishedGold, Left - Border, Top, Border, BarH);
	DrawRect(TarnishedGold, Left + BarW, Top, Border, BarH);

	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (!Font)
	{
		return;
	}
	const float TextScale = FMath::Max(0.85f, L.Scale * 0.95f);

	// Tooltip while the cursor rests on the strip.
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (PlayerOwner && PlayerOwner->GetMousePosition(MouseX, MouseY)
		&& MouseX >= Left && MouseX <= Left + BarW && MouseY >= Top - 4.0f * L.Scale && MouseY <= Canvas->ClipY)
	{
		const FString Label = Stats->GetLevel() >= UGrimVaultStatsComponent::MaxLevel
			? FString::Printf(TEXT("Level %d  (max level)"), Stats->GetLevel())
			: FString::Printf(TEXT("Level %d   XP %d / %d  (%.0f%%)"), Stats->GetLevel(), Stats->GetExperience(),
				Stats->GetExperienceToNextLevel(), Pct * 100.0f);
		float TextW = 0.0f;
		float TextH = 0.0f;
		Canvas->TextSize(Font, Label, TextW, TextH, TextScale, TextScale);
		const float Pad = 6.0f * L.Scale;
		const float BoxX = FMath::Clamp(MouseX - TextW * 0.5f, Pad, Canvas->ClipX - TextW - 3.0f * Pad);
		const float BoxY = Top - TextH - 3.0f * Pad;
		DrawRect(TooltipBg, BoxX - Pad, BoxY - Pad * 0.5f, TextW + 2.0f * Pad, TextH + Pad);
		FCanvasTextItem Text(FVector2D(BoxX, BoxY), FText::FromString(Label), Font, Bone);
		Text.Scale = FVector2D(TextScale);
		Text.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(Text);
	}

	// "LEVEL UP!" banner above the action bar, fading out.
	constexpr double BannerSeconds = 2.5;
	const UWorld* World = GetWorld();
	const double Since = World ? World->GetTimeSeconds() - Hero->GetLevelUpTime() : BannerSeconds;
	if (Since >= 0.0 && Since < BannerSeconds)
	{
		const float Alpha = FMath::Clamp(static_cast<float>((BannerSeconds - Since) / 1.0), 0.0f, 1.0f);
		UFont* BannerFont = GEngine->GetMediumFont();
		const float BannerScale = FMath::Max(1.4f, L.Scale * 1.8f);
		const FString Banner = FString::Printf(TEXT("LEVEL UP!  %d"), Stats->GetLevel());
		float TextW = 0.0f;
		float TextH = 0.0f;
		Canvas->TextSize(BannerFont, Banner, TextW, TextH, BannerScale, BannerScale);
		FCanvasTextItem Text(FVector2D(Canvas->ClipX * 0.5f - TextW * 0.5f, L.BarPos.Y - TextH - 18.0f * L.Scale),
			FText::FromString(Banner), BannerFont, FLinearColor(0.95f, 0.78f, 0.35f, Alpha));
		Text.Scale = FVector2D(BannerScale);
		Text.EnableShadow(FLinearColor(0.0f, 0.0f, 0.0f, Alpha));
		Canvas->DrawItem(Text);
	}
}

void AGrimVaultHUD::DrawFps(float Scale)
{
	// Real time, so pause or time dilation do not change the reading.
	++FpsFrames;
	FpsTime += FApp::GetDeltaTime();
	if (FpsTime >= 0.25)
	{
		ShownFps = FpsFrames / FpsTime;
		FpsFrames = 0;
		FpsTime = 0.0;
	}

	const FLinearColor Color = ShownFps < 30.0f ? FLinearColor(0.9f, 0.2f, 0.1f)
		: ShownFps < 60.0f ? FLinearColor(0.91f, 0.6f, 0.24f) : Bone;
	FCanvasTextItem Text(FVector2D(Margin * Scale, Margin * Scale), FText::FromString(FString::Printf(TEXT("%d FPS"), FMath::RoundToInt(ShownFps))),
		GEngine->GetMediumFont(), Color);
	Text.Scale = FVector2D(FMath::Max(1.0f, Scale));
	Text.EnableShadow(FLinearColor::Black);
	Canvas->DrawItem(Text);
}

void AGrimVaultHUD::ResetMap(const ADungeonLevelActor& Dungeon)
{
	const FIntPoint Grid = Dungeon.GetGridSize();
	MapVersion = Dungeon.GetBuildVersion();
	DamageNumbers.Reset();
	Explored.Init(0, Grid.X * Grid.Y);
	TorchCells.Reset();
	// The loader reports torch cells as walls ("as"), so take them from the torch actors.
	for (TActorIterator<AGrimVaultTorch> It(GetWorld()); It; ++It)
	{
		TorchCells.Add(Dungeon.WorldToCell(It->GetActorLocation()));
	}
	// Both stairs likewise report as floor; the pit is the stairs down.
	StairsCells.Reset();
	PitCells.Reset();
	for (TActorIterator<AGrimVaultStairs> It(GetWorld()); It; ++It)
	{
		(It->IsA<AGrimVaultPit>() ? PitCells : StairsCells).Add(Dungeon.WorldToCell(It->GetActorLocation()));
	}
}

void AGrimVaultHUD::DrawMinimap(float Scale)
{
	if (!CachedDungeon.IsValid())
	{
		TActorIterator<ADungeonLevelActor> It(GetWorld());
		CachedDungeon = It ? *It : nullptr;
	}
	const ADungeonLevelActor* Dungeon = CachedDungeon.Get();
	if (!Dungeon)
	{
		return;
	}
	const FIntPoint Grid = Dungeon->GetGridSize();
	if (Grid.X <= 0 || Grid.Y <= 0)
	{
		return;
	}
	if (Dungeon->GetBuildVersion() != MapVersion || Explored.Num() != Grid.X * Grid.Y)
	{
		ResetMap(*Dungeon);
	}

	// Hero position in cells (fractional), in the dungeon's own space.
	const APawn* Hero = GetOwningPawn();
	FVector2D HeroCell(-1.0, -1.0);
	if (Hero)
	{
		const FVector Local = Dungeon->GetActorTransform().InverseTransformPosition(Hero->GetActorLocation());
		HeroCell = FVector2D(Local.X, Local.Y) / Dungeon->CellSize;
		const FIntPoint Centre(FMath::FloorToInt32(HeroCell.X), FMath::FloorToInt32(HeroCell.Y));
		for (int32 Y = FMath::Max(0, Centre.Y - RevealRadius); Y <= FMath::Min(Grid.Y - 1, Centre.Y + RevealRadius); ++Y)
		{
			for (int32 X = FMath::Max(0, Centre.X - RevealRadius); X <= FMath::Min(Grid.X - 1, Centre.X + RevealRadius); ++X)
			{
				if (FMath::Square(X - Centre.X) + FMath::Square(Y - Centre.Y) <= FMath::Square(RevealRadius))
				{
					Explored[Y * Grid.X + X] = 1;
				}
			}
		}
	}

	const UGrimVaultGameUserSettings* User = UGrimVaultGameUserSettings::Get();
	if (User && !User->bShowMinimap)
	{
		return;
	}

	// Panel in the top-right corner; the level is scaled to fit it, keeping its shape, and centred.
	const float Size = MapSize * Scale;
	const float Left = Canvas->ClipX - Margin * Scale - Size;
	const float Top = Margin * Scale;
	const float Border = FMath::Max(1.0f, 1.5f * Scale);
	DrawRect(PanelColor, Left, Top, Size, Size);
	DrawRect(Bone, Left - Border, Top - Border, Size + 2 * Border, Border);
	DrawRect(Bone, Left - Border, Top + Size, Size + 2 * Border, Border);
	DrawRect(Bone, Left - Border, Top, Border, Size);
	DrawRect(Bone, Left + Size, Top, Border, Size);

	// The map turns with the camera, so moving up on screen moves up on the map. Cell space (x, y) goes
	// to screen space as (x, y) . (camera right, -camera forward), both taken in the dungeon's space.
	const APlayerController* Player = GetOwningPlayerController();
	const double Yaw = FMath::DegreesToRadians(
		(Player && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraRotation().Yaw : 0.0) - Dungeon->GetActorRotation().Yaw);
	const double Sin = FMath::Sin(Yaw);
	const double Cos = FMath::Cos(Yaw);
	auto Project = [Sin, Cos](const FVector2D& P) { return FVector2D(-P.X * Sin + P.Y * Cos, -P.X * Cos - P.Y * Sin); };

	// Scale the turned level to fit inside the panel, centred.
	FBox2D Bounds(ForceInit);
	for (const FVector2D Corner : { FVector2D(0, 0), FVector2D(Grid.X, 0), FVector2D(0, Grid.Y), FVector2D(Grid.X, Grid.Y) })
	{
		Bounds += Project(Corner);
	}
	const float Inset = 6.0f * Scale;
	const double Cell = (Size - 2 * Inset) / FMath::Max(Bounds.GetSize().X, Bounds.GetSize().Y);
	const FVector2D Origin = FVector2D(Left + Size * 0.5f, Top + Size * 0.5f) - Bounds.GetCenter() * Cell;
	auto ToScreen = [&](const FVector2D& P) { return Origin + Project(P) * Cell; };

	// All cells go into one triangle list: a quad per run of same-coloured explored cells in a row.
	TArray<FCanvasUVTri> Triangles;
	auto AddTriangle = [&Triangles](const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color)
	{
		FCanvasUVTri& T = Triangles.AddDefaulted_GetRef();
		T.V0_Pos = A;
		T.V1_Pos = B;
		T.V2_Pos = C;
		T.V0_Color = T.V1_Color = T.V2_Color = Color;
	};
	auto AddQuad = [&](const FVector2D& Min, const FVector2D& Max, const FLinearColor& Color)
	{
		const FVector2D A = ToScreen(Min), B = ToScreen(FVector2D(Max.X, Min.Y)), C = ToScreen(Max), D = ToScreen(FVector2D(Min.X, Max.Y));
		AddTriangle(A, B, C, Color);
		AddTriangle(A, C, D, Color);
	};

	for (int32 Y = 0; Y < Grid.Y; ++Y)
	{
		int32 RunStart = 0;
		FLinearColor RunColor = FLinearColor::Transparent;
		for (int32 X = 0; X <= Grid.X; ++X)
		{
			FLinearColor Color = FLinearColor::Transparent;
			if (X < Grid.X && Explored[Y * Grid.X + X])
			{
				Color = TileColor(Dungeon->GetTileName(FIntPoint(X, Y)));
			}
			if (X == Grid.X || !Color.Equals(RunColor))
			{
				if (RunColor.A > 0.0f)
				{
					AddQuad(FVector2D(RunStart, Y), FVector2D(X, Y + 1), RunColor);
				}
				RunStart = X;
				RunColor = Color;
			}
		}
	}

	const auto AddStairs = [&](const TSet<FIntPoint>& Cells, const FLinearColor& Color)
	{
		for (const FIntPoint& Stairs : Cells)
		{
			if (Stairs.X >= 0 && Stairs.Y >= 0 && Stairs.X < Grid.X && Stairs.Y < Grid.Y && Explored[Stairs.Y * Grid.X + Stairs.X])
			{
				AddQuad(FVector2D(Stairs.X, Stairs.Y), FVector2D(Stairs.X + 1.0, Stairs.Y + 1.0), Color);
			}
		}
	};
	AddStairs(StairsCells, TileColor(TEXT("stairs_up")));
	AddStairs(PitCells, TileColor(TEXT("stairs_down")));

	// Torches as small amber squares on their wall cell.
	for (const FIntPoint& Torch : TorchCells)
	{
		if (Torch.X >= 0 && Torch.Y >= 0 && Torch.X < Grid.X && Torch.Y < Grid.Y && Explored[Torch.Y * Grid.X + Torch.X])
		{
			AddQuad(FVector2D(Torch.X + 0.15, Torch.Y + 0.15), FVector2D(Torch.X + 0.85, Torch.Y + 0.85), TorchColor);
		}
	}

	if (Triangles.Num() > 0)
	{
		FCanvasTriangleItem Map(Triangles, GWhiteTexture);
		Map.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Map);
	}

	// The hero: always shown, pulsing slowly so it is easy to find.
	if (Hero)
	{
		const float Dot = FMath::Max(5.0f * Scale, float(Cell) * 1.2f);
		const FVector2D Pos = ToScreen(HeroCell);
		if (Pos.X >= Left && Pos.X <= Left + Size && Pos.Y >= Top && Pos.Y <= Top + Size)
		{
			const float Pulse = 0.7f + 0.3f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 5.0);
			DrawRect(FLinearColor::Black, Pos.X - Dot * 0.5f - 1.0f, Pos.Y - Dot * 0.5f - 1.0f, Dot + 2.0f, Dot + 2.0f);
			DrawRect(FLinearColor(Pulse, Pulse * 0.95f, Pulse * 0.85f), Pos.X - Dot * 0.5f, Pos.Y - Dot * 0.5f, Dot, Dot);
		}
	}
}
