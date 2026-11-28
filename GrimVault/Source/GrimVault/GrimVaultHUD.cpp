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
#include "GrimVaultPit.h"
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
	static ConstructorHelpers::FObjectFinder<UTexture2D> GlassOverlay(TEXT("/Game/UI/Textures/T_UI_OrbGlassOverlay.T_UI_OrbGlassOverlay"));

	HealthOrbMaterial = HealthMat.Object;
	ManaOrbMaterial = ManaMat.Object;
	HealthOrbFrameTex = HealthFrame.Object;
	ManaOrbFrameTex = ManaFrame.Object;
	SkillBarFrameTex = BarFrame.Object;
	SkillSlotEmptyTex = SlotEmpty.Object;
	SkillSwordAttackTex = SwordAttackIcon.Object;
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
}

AGrimVaultHUD::FActionBarLayout AGrimVaultHUD::ComputeActionBarLayout(float ViewportW, float ViewportH) const
{
	FActionBarLayout L;
	L.Scale = FMath::Max(0.5f, ViewportH / 1080.0f);
	L.OrbSize = 144.0f * L.Scale;
	L.FrameSize = L.OrbSize / OrbApertureRatio;
	L.SlotSize = 60.0f * L.Scale;
	L.SlotGap = 9.0f * L.Scale;

	const float TotalSlotsW = SkillSlotCount * L.SlotSize + (SkillSlotCount - 1) * L.SlotGap;
	L.BarWidth = TotalSlotsW / 0.72f;
	L.BarHeight = L.BarWidth * (512.0f / 1408.0f);

	const float CenterX = ViewportW * 0.5f;
	L.BarPos = FVector2D(CenterX - L.BarWidth * 0.5f, ViewportH - 8.0f * L.Scale - L.BarHeight);
	L.SlotsOrigin = FVector2D(CenterX - TotalSlotsW * 0.5f, L.BarPos.Y + L.BarHeight * 0.47f);

	// Push orbs out toward the bottom corners to keep both isometric combat diagonals clickable,
	// while clamping on ultrawide displays so they remain in peripheral vision.
	const float EdgeMargin = L.FrameSize * 0.5f + 16.0f * L.Scale;
	const float MaxFromBar = 560.0f * L.Scale;
	const float MinFromBar = L.OrbSize * 0.72f;
	const float DesiredHealthX = FMath::Clamp(EdgeMargin, L.BarPos.X - MaxFromBar, L.BarPos.X - MinFromBar);
	const float DesiredManaX = FMath::Clamp(ViewportW - EdgeMargin, L.BarPos.X + L.BarWidth + MinFromBar, L.BarPos.X + L.BarWidth + MaxFromBar);
	const float OrbCenterY = ViewportH - 8.0f * L.Scale - L.FrameSize * 0.5f;
	L.HealthCenter = FVector2D(DesiredHealthX, OrbCenterY);
	L.ManaCenter = FVector2D(DesiredManaX, OrbCenterY);

	const float ChainH = 34.0f * L.Scale;
	const float ChainY = ViewportH - 76.0f * L.Scale;
	const float LeftX0 = L.HealthCenter.X + L.OrbSize * 0.30f;
	const float LeftX1 = L.BarPos.X + 24.0f * L.Scale;
	L.LeftChainPos = FVector2D(LeftX0, ChainY);
	L.LeftChainSize = FVector2D(FMath::Max(0.0f, LeftX1 - LeftX0), ChainH);

	const float RightX0 = L.BarPos.X + L.BarWidth - 24.0f * L.Scale;
	const float RightX1 = L.ManaCenter.X - L.OrbSize * 0.30f;
	L.RightChainPos = FVector2D(RightX0, ChainY);
	L.RightChainSize = FVector2D(FMath::Max(0.0f, RightX1 - RightX0), ChainH);
	return L;
}

bool AGrimVaultHUD::IsPointOverHUD(const FVector2D& ScreenPos) const
{
	FVector2D ViewportSize(1920.0f, 1080.0f);
	if (Canvas && Canvas->ClipX > 0.0f && Canvas->ClipY > 0.0f)
	{
		ViewportSize = FVector2D(Canvas->ClipX, Canvas->ClipY);
	}
	else if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
	}
	if (ViewportSize.X <= 0.0f || ViewportSize.Y <= 0.0f)
	{
		return false;
	}

	const FActionBarLayout L = ComputeActionBarLayout(ViewportSize.X, ViewportSize.Y);
	const float HitRadius = L.OrbSize * 0.60f;
	if (FVector2D::Distance(ScreenPos, L.HealthCenter) <= HitRadius
		|| FVector2D::Distance(ScreenPos, L.ManaCenter) <= HitRadius)
	{
		return true;
	}

	const float BarTopHit = L.BarPos.Y + L.BarHeight * 0.22f;
	if (ScreenPos.X >= L.BarPos.X && ScreenPos.X <= L.BarPos.X + L.BarWidth
		&& ScreenPos.Y >= BarTopHit && ScreenPos.Y <= ViewportSize.Y)
	{
		return true;
	}

	const float MinimapSize = MapSize * L.Scale;
	const float MinimapLeft = ViewportSize.X - Margin * L.Scale - MinimapSize;
	const float MinimapTop = Margin * L.Scale;
	if (ScreenPos.X >= MinimapLeft && ScreenPos.X <= MinimapLeft + MinimapSize
		&& ScreenPos.Y >= MinimapTop && ScreenPos.Y <= MinimapTop + MinimapSize)
	{
		return true;
	}
	return false;
}

int32 AGrimVaultHUD::GetSkillSlotAtPoint(const FVector2D& ScreenPos) const
{
	FVector2D ViewportSize(1920.0f, 1080.0f);
	if (Canvas && Canvas->ClipX > 0.0f && Canvas->ClipY > 0.0f)
	{
		ViewportSize = FVector2D(Canvas->ClipX, Canvas->ClipY);
	}
	else if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
	}
	if (ViewportSize.X <= 0.0f || ViewportSize.Y <= 0.0f)
	{
		return -1;
	}

	const FActionBarLayout L = ComputeActionBarLayout(ViewportSize.X, ViewportSize.Y);
	for (int32 Index = 0; Index < SkillSlotCount; ++Index)
	{
		const FVector2D SlotPos(L.SlotsOrigin.X + Index * (L.SlotSize + L.SlotGap), L.SlotsOrigin.Y);
		if (ScreenPos.X >= SlotPos.X && ScreenPos.X <= SlotPos.X + L.SlotSize
			&& ScreenPos.Y >= SlotPos.Y && ScreenPos.Y <= SlotPos.Y + L.SlotSize)
		{
			return Index;
		}
	}
	return -1;
}

void AGrimVaultHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}
	const float Scale = Canvas->ClipY / 1080.0f;
	DrawEnemyHealthBars(Scale);
	DrawFps(Scale);
	DrawMinimap(Scale);
	DrawActionBar(Scale);
}

void AGrimVaultHUD::DrawEnemyHealthBars(float Scale)
{
	UWorld* World = GetWorld();
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (!World || !Canvas)
	{
		return;
	}

	const APlayerController* Player = GetOwningPlayerController();
	double MouseX = -10000.0;
	double MouseY = -10000.0;
	const bool bHasMouse = Player && Player->GetMousePosition(MouseX, MouseY);
	const FVector2D MousePos(MouseX, MouseY);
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
		const FVector BodyProj = Canvas->Project(Enemy->GetActorLocation());
		const FVector HeadProj = Canvas->Project(Enemy->GetActorLocation() + FVector(0.0, 0.0, HalfHeight + 45.0f));
		if (HeadProj.Z <= 0.0f || HeadProj.X < -BarW || HeadProj.X > Canvas->ClipX + BarW || HeadProj.Y < 0.0f || HeadProj.Y > Canvas->ClipY)
		{
			continue;
		}

		const bool bDamaged = Enemy->GetHealth() < Enemy->GetMaxHealth();
		const bool bHovered = bHasMouse && BodyProj.Z > 0.0f
			&& (FVector2D::Distance(MousePos, FVector2D(BodyProj.X, BodyProj.Y)) <= 110.0f * Scale
				|| FVector2D::Distance(MousePos, FVector2D(HeadProj.X, HeadProj.Y)) <= 90.0f * Scale);
		const UGrimVaultEnemyAIComponent* AI = Enemy->GetAIComponent();
		const bool bEngaged = AI && (AI->GetState() == EGrimVaultEnemyState::Chasing || AI->GetState() == EGrimVaultEnemyState::Attacking)
			&& Hero && FVector::Dist2D(HeroLoc, Enemy->GetActorLocation()) <= 1200.0;

		if (!bDamaged && !bHovered && !bEngaged)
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

void AGrimVaultHUD::DrawOrbTooltip(const FVector2D& OrbCenter, float OrbRadius, float Scale,
	const FString& Label, const FLinearColor& AccentColor)
{
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	if (!Canvas || !Font)
	{
		return;
	}
	const float TextScale = FMath::Max(0.95f, Scale * 1.0f);
	float TextW = 0.0f;
	float TextH = 0.0f;
	Canvas->TextSize(Font, Label, TextW, TextH, TextScale, TextScale);

	const float PadX = 14.0f * Scale;
	const float PadY = 7.0f * Scale;
	const float BoxW = TextW + PadX * 2.0f;
	const float BoxH = TextH + PadY * 2.0f;
	const float Left = FMath::Clamp(OrbCenter.X - BoxW * 0.5f, 8.0f * Scale, Canvas->ClipX - BoxW - 8.0f * Scale);
	const float Top = OrbCenter.Y - OrbRadius - 22.0f * Scale - BoxH;
	const float Border = FMath::Max(1.0f, 1.5f * Scale);

	DrawRect(TooltipBg, Left, Top, BoxW, BoxH);
	DrawRect(AccentColor, Left - Border, Top - Border, BoxW + 2.0f * Border, Border);
	DrawRect(TarnishedGold, Left - Border, Top + BoxH, BoxW + 2.0f * Border, Border);
	DrawRect(TarnishedGold, Left - Border, Top, Border, BoxH);
	DrawRect(TarnishedGold, Left + BoxW, Top, Border, BoxH);

	FCanvasTextItem TextItem(FVector2D(Left + PadX, Top + PadY), FText::FromString(Label), Font, Bone);
	TextItem.Scale = FVector2D(TextScale);
	TextItem.EnableShadow(FLinearColor::Black);
	Canvas->DrawItem(TextItem);
}

void AGrimVaultHUD::DrawSkillTooltip(const FVector2D& SlotCenter, float SlotTopY, float Scale,
	const FString& Label, const FLinearColor& AccentColor)
{
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	if (!Canvas || !Font)
	{
		return;
	}
	const float TextScale = FMath::Max(0.90f, Scale * 0.95f);
	float TextW = 0.0f;
	float TextH = 0.0f;
	Canvas->TextSize(Font, Label, TextW, TextH, TextScale, TextScale);

	const float PadX = 12.0f * Scale;
	const float PadY = 6.0f * Scale;
	const float BoxW = TextW + PadX * 2.0f;
	const float BoxH = TextH + PadY * 2.0f;
	const float Left = FMath::Clamp(SlotCenter.X - BoxW * 0.5f, 8.0f * Scale, Canvas->ClipX - BoxW - 8.0f * Scale);
	const float Top = FMath::Max(8.0f * Scale, SlotTopY - 14.0f * Scale - BoxH);
	const float Border = FMath::Max(1.0f, 1.5f * Scale);

	DrawRect(TooltipBg, Left, Top, BoxW, BoxH);
	DrawRect(AccentColor, Left - Border, Top - Border, BoxW + 2.0f * Border, Border);
	DrawRect(TarnishedGold, Left - Border, Top + BoxH, BoxW + 2.0f * Border, Border);
	DrawRect(TarnishedGold, Left - Border, Top, Border, BoxH);
	DrawRect(TarnishedGold, Left + BoxW, Top, Border, BoxH);

	FCanvasTextItem TextItem(FVector2D(Left + PadX, Top + PadY), FText::FromString(Label), Font, Bone);
	TextItem.Scale = FVector2D(TextScale);
	TextItem.EnableShadow(FLinearColor::Black);
	Canvas->DrawItem(TextItem);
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

	// 0. Low-profile demonic chain rails behind the orbs and altar bar (click-through in combat)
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

	// 3. Center desecrated altar bar (overlapping the plain inner bezels of both orbs)
	DrawTextureTile(Canvas, SkillBarFrameTex, L.BarPos, FVector2D(L.BarWidth, L.BarHeight));

	// Cursor position for slot hover highlight and orb numeric tooltips
	const APlayerController* Player = GetOwningPlayerController();
	double MouseX = -10000.0;
	double MouseY = -10000.0;
	const bool bHasMouse = Player && Player->GetMousePosition(MouseX, MouseY);
	const FVector2D MousePos(MouseX, MouseY);

	// 4. Five skill slots with key labels "1".."5" (Slot 1 = Sword Attack)
	UFont* SlotFont = GEngine ? GEngine->GetSmallFont() : nullptr;
	const float KeyScale = FMath::Max(0.85f, L.Scale * 0.95f);
	const float HoverBorder = FMath::Max(1.0f, 1.5f * L.Scale);
	int32 HoveredSlotIndex = -1;
	FVector2D HoveredSlotCenter = FVector2D::ZeroVector;
	for (int32 Index = 0; Index < SkillSlotCount; ++Index)
	{
		const FVector2D SlotPos(L.SlotsOrigin.X + Index * (L.SlotSize + L.SlotGap), L.SlotsOrigin.Y);
		const FVector2D SlotSizeVec(L.SlotSize, L.SlotSize);
		DrawTextureTile(Canvas, SkillSlotEmptyTex, SlotPos, SlotSizeVec);

		const bool bActive = (Index == 0) && Hero && Hero->IsAttacking();
		if (Index == 0 && SkillSwordAttackTex)
		{
			const float IconInset = L.SlotSize * 0.11f;
			const FVector2D IconPos(SlotPos.X + IconInset, SlotPos.Y + IconInset);
			const FVector2D IconSize(L.SlotSize - IconInset * 2.0f, L.SlotSize - IconInset * 2.0f);
			const FLinearColor IconTint = bActive ? FLinearColor(1.25f, 1.15f, 1.0f, 1.0f) : FLinearColor::White;
			DrawTextureTile(Canvas, SkillSwordAttackTex, IconPos, IconSize, IconTint);
		}

		const bool bHovered = bHasMouse
			&& MousePos.X >= SlotPos.X && MousePos.X <= SlotPos.X + L.SlotSize
			&& MousePos.Y >= SlotPos.Y && MousePos.Y <= SlotPos.Y + L.SlotSize;
		if (bHovered)
		{
			HoveredSlotIndex = Index;
			HoveredSlotCenter = FVector2D(SlotPos.X + L.SlotSize * 0.5f, SlotPos.Y + L.SlotSize * 0.5f);
		}

		if (bActive || bHovered)
		{
			const FLinearColor GlowRim = bActive
				? FLinearColor(1.0f, 0.72f, 0.28f, 0.95f)
				: FLinearColor(HellfireEmber.R, HellfireEmber.G, HellfireEmber.B, 0.75f);
			DrawRect(GlowRim, SlotPos.X, SlotPos.Y, L.SlotSize, HoverBorder);
			DrawRect(GlowRim, SlotPos.X, SlotPos.Y + L.SlotSize - HoverBorder, L.SlotSize, HoverBorder);
			DrawRect(GlowRim, SlotPos.X, SlotPos.Y, HoverBorder, L.SlotSize);
			DrawRect(GlowRim, SlotPos.X + L.SlotSize - HoverBorder, SlotPos.Y, HoverBorder, L.SlotSize);
		}

		if (SlotFont)
		{
			const FText KeyText = FText::AsNumber(Index + 1);
			const FVector2D KeyPos(SlotPos.X + 6.0f * L.Scale, SlotPos.Y + 4.0f * L.Scale);
			if (Index == 0)
			{
				float NumW = 0.0f;
				float NumH = 0.0f;
				Canvas->TextSize(SlotFont, KeyText.ToString(), NumW, NumH, KeyScale, KeyScale);
				const float Pad = 2.0f * L.Scale;
				DrawRect(TooltipBg, KeyPos.X - Pad, KeyPos.Y - Pad * 0.5f, NumW + Pad * 2.0f, NumH + Pad);
			}
			FCanvasTextItem KeyLabel(
				KeyPos,
				KeyText,
				SlotFont,
				FLinearColor(Bone.R, Bone.G, Bone.B, 0.92f));
			KeyLabel.Scale = FVector2D(KeyScale);
			KeyLabel.EnableShadow(FLinearColor::Black);
			Canvas->DrawItem(KeyLabel);
		}
	}

	// 5. Tooltip on mouse hover over Skill 1 or either resource orb
	if (HoveredSlotIndex == 0)
	{
		const int32 Dmg = FMath::RoundToInt(Hero ? Hero->GetDamage() : 25.0f);
		DrawSkillTooltip(HoveredSlotCenter, L.BarPos.Y, L.Scale,
			FString::Printf(TEXT("Sword Attack [1]  |  Dmg: %d"), Dmg), HellfireEmber);
	}
	else if (bHasMouse)
	{
		const float OrbRadius = L.OrbSize * 0.55f;
		if (FVector2D::Distance(MousePos, L.HealthCenter) <= OrbRadius)
		{
			DrawOrbTooltip(L.HealthCenter, OrbRadius, L.Scale,
				FString::Printf(TEXT("HP: %d / %d"), FMath::RoundToInt(HealthCur), FMath::RoundToInt(HealthMax)),
				DriedBlood);
		}
		else if (FVector2D::Distance(MousePos, L.ManaCenter) <= OrbRadius)
		{
			DrawOrbTooltip(L.ManaCenter, OrbRadius, L.Scale,
				FString::Printf(TEXT("Mana: %d / %d"), FMath::RoundToInt(ManaCur), FMath::RoundToInt(ManaMax)),
				ArcaneBlue);
		}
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
