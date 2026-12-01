// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultCharacter.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/Skeleton.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GrimVaultDoor.h"
#include "GrimVaultAudio.h"
#include "GrimVaultElementalStrikeWave.h"
#include "GrimVaultEnemy.h"
#include "GrimVaultGameModeBase.h"
#include "GrimVaultHeroAnimInstance.h"
#include "GrimVaultHUD.h"
#include "GrimVaultPlayerController.h"
#include "GrimVaultWeaponData.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float FlySpeed = 1500.0f;
	constexpr float MinArmLength = 800.0f;
	constexpr float MaxArmLength = 3000.0f;
	constexpr float OverviewArmLength = 14000.0f;

	// Stick radius below which a gamepad stick counts as released.
	constexpr float GamepadDeadZone = 0.25f;

	// Isometric view: looking down at 55 degrees, rotated 45 degrees so the grid reads as diamonds.
	const FRotator CameraRotation(-55.0f, 45.0f, 0.0f);
	const FRotator OverviewRotation(-85.0f, 45.0f, 0.0f);

	// The Warlord (170 cm modelled height) is scaled to match the 384 cm capsule and 400 cm cathedral doors.
	constexpr float PlayerBodyScale = 2.15f;
	constexpr float PlayerCapsuleRadius = 84.0f;
	constexpr float PlayerCapsuleHalfHeight = 192.0f;

	// Rim light, in the camera arm's frame (55 degrees down, so +Z leans away from the camera): about 2 m behind the
	// hero as the camera sees it, 2.5 m up and a little to the right. 800 cd is about 80 lux at that 3.2 m: the armour is dark metal, and only the grazing highlight shows.
	const FVector RimLightOffset(-90.0f, 120.0f, 307.0f);
	constexpr float RimLightIntensity = 800.0f;
	const FLinearColor RimLightColor(0.55f, 0.68f, 1.0f);

	// Only Left_Slash is active for now (index 0 in each weapon's AttackAnims).
	constexpr int32 EnabledAttack = 0;

	// Fraction of a swing after which another right click is queued instead of dropped.
	constexpr float AttackBufferStart = 0.5f;

	// The weapon light snaps on with the effect and dies away just after it (fade per second), and reaches ~4.5 m.
	constexpr float WeaponLightFadeIn = 20.0f;
	constexpr float WeaponLightFadeOut = 5.0f;
	constexpr float WeaponLightRadius = 450.0f;

	const FName WeaponSocket(TEXT("weapon_r"));
	const FName WeaponMoveSpeedSource(TEXT("Weapon"));
	const FName AttributeMoveSpeedSource(TEXT("Attributes"));
	const FName WeaponStatsSource(TEXT("Weapon"));
	const TCHAR* WeaponAssets[] = {
		TEXT("/Game/Characters/Weapons/DA_Sword_01.DA_Sword_01"),
		TEXT("/Game/Characters/Weapons/DA_Sword_02.DA_Sword_02"),
		TEXT("/Game/Characters/Weapons/DA_Sword_03.DA_Sword_03"),
	};

	bool IsBlockedByClosedDoor(UWorld* World, const FVector& Start, const FVector& End)
	{
		const FVector Dir = End - Start;
		for (TActorIterator<AGrimVaultDoor> DoorIt(World); DoorIt; ++DoorIt)
		{
			if (DoorIt->IsClosed() && FMath::LineBoxIntersection(DoorIt->GetDoorwayBox(), Start, End, Dir))
			{
				return true;
			}
		}
		return false;
	}
}

FRotator AGrimVaultCharacter::GetPlayCameraRotation()
{
	return CameraRotation;
}

AGrimVaultCharacter::AGrimVaultCharacter()
{
	Stats = CreateDefaultSubobject<UGrimVaultStatsComponent>(TEXT("Stats"));
	Inventory = CreateDefaultSubobject<UGrimVaultInventoryComponent>(TEXT("Inventory"));

	GetCapsuleComponent()->InitCapsuleSize(PlayerCapsuleRadius, PlayerCapsuleHalfHeight);

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	// The hero faces the mouse cursor (see Tick), not the walking direction.
	Movement->bOrientRotationToMovement = false;
	Movement->RotationRate = FRotator(0.0f, 1140.0f, 0.0f);
	Movement->JumpZVelocity = 600.0f;
	Movement->AirControl = 0.4f;
	Movement->MaxWalkSpeed = BaseWalkSpeed;
	Movement->MaxAcceleration = BaseMaxAcceleration;
	Movement->BrakingDecelerationWalking = BaseBrakingDeceleration;
	Movement->GroundFriction = 10.0f;
	Movement->BrakingFrictionFactor = 1.5f;
	Movement->MaxFlySpeed = FlySpeed;
	Movement->BrakingDecelerationFlying = 6000.0f;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> WarlordMesh(TEXT("/Game/Characters/Warlord/SK_Warlord.SK_Warlord"));
	static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> RollAnim(TEXT("/Game/Characters/Warlord/A_Warlord_Roll_Dodge_3.A_Warlord_Roll_Dodge_3"));
	DodgeAnim = RollAnim.Object;

	// The hero stands on the capsule's bottom; the mesh faces +Y, the actor +X.
	USkeletalMeshComponent* Body = GetMesh();
	Body->SetSkeletalMesh(WarlordMesh.Object);
	Body->SetRelativeLocationAndRotation(FVector(0.0f, 0.0f, -PlayerCapsuleHalfHeight), FRotator(0.0f, -90.0f, 0.0f));
	Body->SetRelativeScale3D(FVector(PlayerBodyScale));
	Body->SetAnimInstanceClass(UGrimVaultHeroAnimInstance::StaticClass());
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Floor decals (the blood at the start) would paint the feet.
	Body->SetReceivesDecals(false);

	Weapon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Weapon"));
	Weapon->SetupAttachment(Body, WeaponSocket);
	Weapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Weapon->SetReceivesDecals(false);

	for (const TCHAR* Path : WeaponAssets)
	{
		ConstructorHelpers::FObjectFinder<UGrimVaultWeaponData> Data(Path);
		if (Data.Succeeded())
		{
			Weapons.Add(Data.Object);
		}
	}

	// Fixed camera angle in world space; it follows the hero but never turns with it.
	CameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
	CameraArm->SetupAttachment(GetCapsuleComponent());
	CameraArm->SetUsingAbsoluteRotation(true);
	CameraArm->SetRelativeRotation(CameraRotation);
	CameraArm->TargetArmLength = ArmLength;
	CameraArm->bUsePawnControlRotation = false;
	CameraArm->bDoCollisionTest = false;
	CameraArm->bEnableCameraLag = true;
	CameraArm->CameraLagSpeed = 10.0f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraArm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(50.0f);

	// Hung from the camera arm, which never turns, so the light stays behind the hero on screen whichever way they face.
	RimLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("RimLight"));
	RimLight->SetupAttachment(CameraArm);
	RimLight->SetRelativeLocation(RimLightOffset);
	RimLight->SetIntensityUnits(ELightUnits::Candelas);
	RimLight->SetIntensity(RimLightIntensity);
	RimLight->SetLightColor(RimLightColor);
	RimLight->SetAttenuationRadius(600.0f);
	RimLight->SetCastShadows(false);
	RimLight->SetVolumetricScatteringIntensity(0.0f);
	RimLight->SetIndirectLightingIntensity(0.0f);
	RimLight->LightingChannels.bChannel0 = false;
	RimLight->LightingChannels.bChannel1 = true;
	Body->LightingChannels.bChannel1 = true;
	Weapon->LightingChannels.bChannel1 = true;

	AmbientAuraLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("AmbientAuraLight"));
	AmbientAuraLight->SetupAttachment(GetCapsuleComponent());
	AmbientAuraLight->SetRelativeLocation(FVector(0.0f, 0.0f, 60.0f));
	AmbientAuraLight->SetIntensityUnits(ELightUnits::Candelas);
	AmbientAuraLight->SetIntensity(16.0f);
	AmbientAuraLight->SetUseTemperature(true);
	AmbientAuraLight->SetTemperature(3400.0f);
	AmbientAuraLight->SetSourceRadius(40.0f);
	AmbientAuraLight->SetAttenuationRadius(560.0f);
	AmbientAuraLight->SetCastShadows(false);
	AmbientAuraLight->SetVolumetricScatteringIntensity(0.4f);
	AmbientAuraLight->SetIndirectLightingIntensity(0.3f);

	// Lighting channel 0 reaches the floor, the walls and the hero alike. Shadows from a blade swinging in the
	// hand would only flicker across the body, so it casts none.
	WeaponLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("WeaponLight"));
	WeaponLight->SetupAttachment(Weapon);
	WeaponLight->SetIntensityUnits(ELightUnits::Candelas);
	WeaponLight->SetIntensity(0.0f);
	WeaponLight->SetAttenuationRadius(WeaponLightRadius);
	WeaponLight->SetCastShadows(false);
	WeaponLight->SetVolumetricScatteringIntensity(1.0f);
	WeaponLight->SetIndirectLightingIntensity(0.5f);
	WeaponLight->SetVisibility(false);
}

void AGrimVaultCharacter::BeginPlay()
{
	Super::BeginPlay();

	Stats->OnStatsChanged.AddUObject(this, &AGrimVaultCharacter::RefreshStats);
	Stats->OnLevelUp.AddUObject(this, &AGrimVaultCharacter::HandleLevelUp);
	RefreshStats();
	Health = MaxHealth;
	Mana = MaxMana;
	if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
	{
		AnimInstance->OnMontageBlendingOut.AddDynamic(this, &AGrimVaultCharacter::OnMontageBlendingOut);
	}
	EquipWeapon(0);
	ApplySpeeds();
	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		PlayerController->SetAudioListenerOverride(CameraArm, FVector::ZeroVector, FRotator::ZeroRotator);
	}
}

void AGrimVaultCharacter::SetHealth(float NewHealth)
{
	Health = FMath::Clamp(NewHealth, 0.0f, MaxHealth);
}

void AGrimVaultCharacter::SetMana(float NewMana)
{
	Mana = FMath::Clamp(NewMana, 0.0f, MaxMana);
}

void AGrimVaultCharacter::ModifyHealth(float Delta)
{
	SetHealth(Health + Delta);
}

void AGrimVaultCharacter::ModifyMana(float Delta)
{
	SetMana(Mana + Delta);
}

void AGrimVaultCharacter::RefreshStats()
{
	const float HealthFraction = MaxHealth > 0.0f ? Health / MaxHealth : 1.0f;
	const float ManaFraction = MaxMana > 0.0f ? Mana / MaxMana : 1.0f;
	MaxHealth = Stats->GetMaxLife();
	MaxMana = Stats->GetMaxMana();
	Health = FMath::Clamp(HealthFraction * MaxHealth, 0.0f, MaxHealth);
	Mana = FMath::Clamp(ManaFraction * MaxMana, 0.0f, MaxMana);
	SetMoveSpeedPercentBonus(AttributeMoveSpeedSource, Stats->GetMoveSpeedBonus());
}

void AGrimVaultCharacter::HandleLevelUp(int32 NewLevel)
{
	if (const UWorld* World = GetWorld())
	{
		LevelUpTime = World->GetTimeSeconds();
	}
	// A level-up refills life and mana (RefreshStats already ran for the new maximums).
	if (IsAlive())
	{
		Health = MaxHealth;
		Mana = MaxMana;
	}
	GrimVaultAudio::Play2D(this, EGrimVaultSound::HeroLevelUp, 0.90f, 1.0f, 1.0f);
	UE_LOG(LogTemp, Log, TEXT("Hero reached level %d (%d unspent attribute points)"), NewLevel, Stats->GetUnspentPoints());
}

bool AGrimVaultCharacter::ApplyDamage(float Amount, AActor* InstigatorActor, EGrimVaultDamageType DamageType)
{
	if (!IsAlive() || bFlying || Amount <= 0.0f)
	{
		return false;
	}
	if (IsDodgeInvulnerable())
	{
		// A real enemy hit that would have landed during the roll: reward the player once per roll.
		if (!bPerfectDodgeRewarded && Cast<AGrimVaultEnemy>(InstigatorActor))
		{
			bPerfectDodgeRewarded = true;
			NextDodgeAllowedTime = 0.0;
			DodgeChainCount = 0;
			GrantEmpower(PerfectDodgeEmpowerWindow, PerfectDodgeDamageMult, PerfectDodgeAttackSpeedMult);
			GrimVaultAudio::Play2D(this, EGrimVaultSound::HeroPerfectDodge, 0.90f, 0.98f, 1.03f);
			UE_LOG(LogTemp, Log, TEXT("Perfect dodge! Dodged %s, cooldown reset, empowered for %.1fs"),
				*InstigatorActor->GetName(), PerfectDodgeEmpowerWindow);
		}
		return false;
	}

	const AGrimVaultEnemy* Attacker = Cast<AGrimVaultEnemy>(InstigatorActor);
	Amount = Stats->ComputeDamageTaken(Amount, DamageType, Attacker ? Attacker->GetEnemyLevel() : 1);

	Health = FMath::Max(0.0f, Health - Amount);
	if (const UWorld* World = GetWorld())
	{
		LastDamagedTime = World->GetTimeSeconds();
	}
	// Both fire sources (lava pool, golem stream) are repeated ticks.
	const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.0f;
	AGrimVaultHUD::AddDamageNumber(this, GetActorLocation() + FVector(0.0, 0.0, HalfHeight + 20.0f), Amount,
		DamageType == EGrimVaultDamageType::Fire ? EGrimVaultDamageNumber::HeroDot : EGrimVaultDamageNumber::HeroHit, this);
	UE_LOG(LogTemp, Log, TEXT("Hero took %.1f damage from %s (Life: %.1f / %.1f)"),
		Amount,
		InstigatorActor ? *InstigatorActor->GetName() : TEXT("Unknown"),
		Health,
		MaxHealth);

	if (Health <= 0.0f)
	{
		Die();
	}
	else if (const UWorld* World = GetWorld(); World && (World->GetTimeSeconds() - LastHurtSoundTime) >= 0.45)
	{
		LastHurtSoundTime = World->GetTimeSeconds();
		GrimVaultAudio::PlayAtLocation(this, EGrimVaultSound::HeroHurt, GetActorLocation(), EGrimVaultAttenuation::Combat, 0.78f, 0.94f, 1.06f);
	}
	return true;
}

void AGrimVaultCharacter::Die()
{
	bAttackQueued = false;
	bQueuedAttackElemental = false;
	bDodgeQueued = false;
	DodgeChainCount = 0;
	FootstepDistance = 0.0f;

	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (bAttacking)
	{
		bAttacking = false;
		bCurrentAttackElemental = false;
		SetAttackEffects(false);
		if (AnimInstance && AttackMontage)
		{
			AnimInstance->Montage_Stop(0.1f, AttackMontage);
		}
		AttackMontage = nullptr;
	}
	if (bDodging)
	{
		bDodging = false;
		if (AnimInstance && DodgeMontage)
		{
			AnimInstance->Montage_Stop(0.1f, DodgeMontage);
		}
		DodgeMontage = nullptr;
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}
	if (UGrimVaultHeroAnimInstance* HeroAnim = Cast<UGrimVaultHeroAnimInstance>(AnimInstance))
	{
		HeroAnim->SetDead(true);
	}
	GrimVaultAudio::PlayAtLocation(this, EGrimVaultSound::HeroDeath, GetActorLocation(), EGrimVaultAttenuation::Combat, 0.95f, 0.97f, 1.03f);
	UE_LOG(LogTemp, Log, TEXT("Hero died (Life reached 0). Press R to restart."));
}

void AGrimVaultCharacter::Revive()
{
	Health = MaxHealth;
	Mana = MaxMana;
	LastDamagedTime = -1000.0;
	LastHurtSoundTime = -1000.0;
	FootstepDistance = 0.0f;
	bAttacking = false;
	bCurrentAttackElemental = false;
	bAttackHitApplied = false;
	bAttackQueued = false;
	bQueuedAttackElemental = false;
	bDodging = false;
	bDodgeQueued = false;
	DodgeChainCount = 0;
	NextDodgeAllowedTime = 0.0;
	AttackMontage = nullptr;
	DodgeMontage = nullptr;
	SetAttackEffects(false);

	if (UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		AnimInstance->StopAllMontages(0.05f);
		if (UGrimVaultHeroAnimInstance* HeroAnim = Cast<UGrimVaultHeroAnimInstance>(AnimInstance))
		{
			HeroAnim->SetDead(false);
		}
	}
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		if (!bFlying)
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
	}
	ApplySpeeds();
}

float AGrimVaultCharacter::GetWeaponDamage() const
{
	return CurrentWeapon ? CurrentWeapon->Damage : 0.0f;
}

float AGrimVaultCharacter::GetDamage() const
{
	return Stats->ComputeHitDamage(BaseDamage + GetWeaponDamage());
}

float AGrimVaultCharacter::RollHitDamage(bool& bOutCrit) const
{
	bOutCrit = Stats->RollCrit();
	return GetDamage() * (bOutCrit ? Stats->GetCritMultiplier() : 1.0f) * GetEmpowerDamageMult();
}

void AGrimVaultCharacter::GrantEmpower(float Duration, float DamageMult, float AttackSpeedMult)
{
	const UWorld* World = GetWorld();
	if (!World || Duration <= 0.0f)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (Now < EmpowerUntilTime && (DamageMult < EmpowerDamageMult || AttackSpeedMult < EmpowerAttackSpeedMult))
	{
		return;
	}
	EmpowerUntilTime = Now + Duration;
	EmpowerDamageMult = DamageMult;
	EmpowerAttackSpeedMult = AttackSpeedMult;
}

float AGrimVaultCharacter::GetEmpowerDamageMult() const
{
	const UWorld* World = GetWorld();
	return (World && World->GetTimeSeconds() < EmpowerUntilTime) ? EmpowerDamageMult : 1.0f;
}

float AGrimVaultCharacter::GetEmpowerAttackSpeedMult() const
{
	const UWorld* World = GetWorld();
	return (World && World->GetTimeSeconds() < EmpowerUntilTime) ? EmpowerAttackSpeedMult : 1.0f;
}

void AGrimVaultCharacter::SetBaseDamage(float NewBaseDamage)
{
	BaseDamage = FMath::Max(0.0f, NewBaseDamage);
}

float AGrimVaultCharacter::ComputeEffectiveGroundSpeed(float BaseSpeed) const
{
	float TotalFlat = 0.0f;
	float TotalPercent = 0.0f;
	for (const TPair<FName, FGrimVaultMovementSpeedModifier>& Entry : MoveSpeedModifiers)
	{
		TotalFlat += Entry.Value.FlatBonus;
		TotalPercent += Entry.Value.PercentBonus;
	}
	const float RawSpeed = (BaseSpeed + TotalFlat) * (1.0f + TotalPercent);
	const float MinSpeed = BaseSpeed * MinMoveSpeedMultiplier;
	const float MaxSpeed = BaseSpeed * MaxMoveSpeedMultiplier;
	return FMath::Clamp(RawSpeed, MinSpeed, MaxSpeed);
}

float AGrimVaultCharacter::GetEffectiveWalkSpeed() const
{
	return ComputeEffectiveGroundSpeed(BaseWalkSpeed);
}

float AGrimVaultCharacter::GetTotalMoveSpeedPercentBonus() const
{
	float TotalPercent = 0.0f;
	for (const TPair<FName, FGrimVaultMovementSpeedModifier>& Entry : MoveSpeedModifiers)
	{
		TotalPercent += Entry.Value.PercentBonus;
	}
	return TotalPercent;
}

float AGrimVaultCharacter::GetTotalMoveSpeedFlatBonus() const
{
	float TotalFlat = 0.0f;
	for (const TPair<FName, FGrimVaultMovementSpeedModifier>& Entry : MoveSpeedModifiers)
	{
		TotalFlat += Entry.Value.FlatBonus;
	}
	return TotalFlat;
}

float AGrimVaultCharacter::GetMoveSpeedMultiplier() const
{
	return BaseWalkSpeed > 0.0f ? (GetEffectiveWalkSpeed() / BaseWalkSpeed) : 1.0f;
}

void AGrimVaultCharacter::SetMoveSpeedModifier(FName SourceId, const FGrimVaultMovementSpeedModifier& Modifier)
{
	if (SourceId.IsNone())
	{
		return;
	}
	if (FMath::IsNearlyZero(Modifier.PercentBonus) && FMath::IsNearlyZero(Modifier.FlatBonus))
	{
		RemoveMoveSpeedModifier(SourceId);
		return;
	}
	MoveSpeedModifiers.Add(SourceId, Modifier);
	ApplySpeeds();
}

void AGrimVaultCharacter::SetMoveSpeedPercentBonus(FName SourceId, float PercentBonus)
{
	FGrimVaultMovementSpeedModifier Modifier;
	Modifier.PercentBonus = PercentBonus;
	SetMoveSpeedModifier(SourceId, Modifier);
}

void AGrimVaultCharacter::RemoveMoveSpeedModifier(FName SourceId)
{
	if (MoveSpeedModifiers.Remove(SourceId) > 0)
	{
		ApplySpeeds();
	}
}

void AGrimVaultCharacter::ClearMoveSpeedModifiers()
{
	if (!MoveSpeedModifiers.IsEmpty())
	{
		MoveSpeedModifiers.Reset();
		ApplySpeeds();
	}
}

void AGrimVaultCharacter::EquipWeapon(int32 Index)
{
	if (!Weapons.IsValidIndex(Index) || !Weapons[Index] || bAttacking || bDodging)
	{
		return;
	}
	CurrentWeapon = Weapons[Index];
	Stats->SetModifiers(WeaponStatsSource, CurrentWeapon->Modifiers);
	Weapon->SetStaticMesh(CurrentWeapon->Mesh);
	CreateWeaponEffects();
	WeaponLight->SetLightColor(CurrentWeapon->AttackLightColor);
	if (!FMath::IsNearlyZero(CurrentWeapon->MoveSpeedBonusPercent))
	{
		SetMoveSpeedPercentBonus(WeaponMoveSpeedSource, CurrentWeapon->MoveSpeedBonusPercent);
	}
	else
	{
		RemoveMoveSpeedModifier(WeaponMoveSpeedSource);
	}
}

void AGrimVaultCharacter::CreateWeaponEffects()
{
	for (UNiagaraComponent* Effect : WeaponEffects)
	{
		if (Effect)
		{
			Effect->DestroyComponent();
		}
	}
	WeaponEffects.Reset();

	if (!CurrentWeapon)
	{
		return;
	}
	const FVector Centre = CurrentWeapon->Mesh ? CurrentWeapon->Mesh->GetBoundingBox().GetCenter() : FVector::ZeroVector;
	for (const TSoftObjectPtr<UNiagaraSystem>& Path : CurrentWeapon->AttackEffects)
	{
		UNiagaraSystem* System = Path.LoadSynchronous();
		if (!System)
		{
			continue;
		}
		UNiagaraComponent* Effect = NewObject<UNiagaraComponent>(this);
		Effect->SetupAttachment(Weapon);
		Effect->SetRelativeLocation(Centre);
		Effect->SetAsset(System);
		Effect->SetAutoActivate(false);
		Effect->SetCastShadow(false);
		Effect->RegisterComponent();
		WeaponEffects.Add(Effect);
	}
	WeaponLight->SetRelativeLocation(Centre);
}

void AGrimVaultCharacter::SetAttackEffects(bool bOn)
{
	bAttackEffectsOn = bOn;
	for (UNiagaraComponent* Effect : WeaponEffects)
	{
		if (bOn)
		{
			Effect->Activate(true);
		}
		else
		{
			// Particles already out live their last few frames.
			Effect->Deactivate();
		}
	}
}

void AGrimVaultCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsAlive() && !bFlying)
	{
		const UWorld* World = GetWorld();
		if (World && World->GetTimeSeconds() - LastDamagedTime >= LifeRegenDelay)
		{
			ModifyHealth(Stats->GetLifeRegen() * DeltaSeconds);
		}
		ModifyMana(Stats->GetManaRegen() * DeltaSeconds);
	}

	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!bDodging && bDodgeQueued && !bFlying && IsAlive())
	{
		if (const UWorld* World = GetWorld(); World && World->GetTimeSeconds() >= NextDodgeAllowedTime)
		{
			bDodgeQueued = false;
			const FVector NextTarget = QueuedDodgeTarget;
			StartDodge(NextTarget, false);
		}
	}

	if (bDodging)
	{
		if (!AnimInstance || !DodgeMontage || !AnimInstance->Montage_IsPlaying(DodgeMontage))
		{
			FinishDodge(true);
		}
		else
		{
			const float Length = DodgeMontage->GetPlayLength();
			const float Alpha = Length > 0.0f ? FMath::Clamp(AnimInstance->Montage_GetPosition(DodgeMontage) / Length, 0.0f, 1.0f) : 1.0f;
			constexpr float MoveStart = 0.08f;
			constexpr float MoveEnd = 0.72f;
			const float PrevU = FMath::Clamp((LastDodgeAlpha - MoveStart) / (MoveEnd - MoveStart), 0.0f, 1.0f);
			const float CurrU = FMath::Clamp((Alpha - MoveStart) / (MoveEnd - MoveStart), 0.0f, 1.0f);
			const float PrevFrac = 0.5f * (1.0f - FMath::Cos(UE_PI * PrevU));
			const float CurrFrac = 0.5f * (1.0f - FMath::Cos(UE_PI * CurrU));
			const float StepDist = DodgeDistance * FMath::Max(0.0f, CurrFrac - PrevFrac);
			LastDodgeAlpha = FMath::Max(LastDodgeAlpha, Alpha);

			if (StepDist > UE_KINDA_SMALL_NUMBER)
			{
				if (UCharacterMovementComponent* Movement = GetCharacterMovement())
				{
					const FVector DeltaMove = DodgeDirection * StepDist;
					FHitResult Hit;
					Movement->SafeMoveUpdatedComponent(DeltaMove, GetActorRotation(), true, Hit);
					if (Hit.IsValidBlockingHit())
					{
						FVector Normal2D(Hit.ImpactNormal.X, Hit.ImpactNormal.Y, 0.0);
						if (Normal2D.Normalize())
						{
							const double Dot = FVector::DotProduct(DodgeDirection, Normal2D);
							const bool bHitEnemy = Hit.GetActor() && Hit.GetActor()->IsA<AGrimVaultEnemy>();
							const bool bBlockedHeadOn = bHitEnemy ? (Dot < -0.5) : (Dot < -0.65);
							if (!bBlockedHeadOn)
							{
								const FVector SlideDelta = FVector::VectorPlaneProject(DeltaMove * (1.0f - Hit.Time), Normal2D);
								if (!SlideDelta.IsNearlyZero())
								{
									FHitResult SlideHit;
									Movement->SafeMoveUpdatedComponent(SlideDelta, GetActorRotation(), true, SlideHit);
								}
							}
						}
					}
				}
			}

			const float YawUnwind = FMath::SmoothStep(0.55f, 0.82f, Alpha);
			const float CurrentYawOffset = FMath::Lerp(DodgeAnimYawOffset, 0.0f, YawUnwind);
			SetActorRotation(FRotator(0.0f, DodgeDirection.Rotation().Yaw + CurrentYawOffset, 0.0f));
		}
	}

	if (!bDodging && !bAttacking && !bFlying && IsAlive())
	{
		FVector CursorPoint;
		if (GetAimPoint(CursorPoint))
		{
			FVector ToCursor = CursorPoint - GetActorLocation();
			ToCursor.Z = 0.0;
			// Skip a cursor right on top of the hero: the yaw would jitter.
			if (ToCursor.SizeSquared() > FMath::Square(50.0))
			{
				const FRotator Current = GetActorRotation();
				const FRotator Target(0.0f, ToCursor.Rotation().Yaw, 0.0f);
				const float TurnRate = GetCharacterMovement()->RotationRate.Yaw;
				SetActorRotation(FMath::RInterpConstantTo(Current, Target, DeltaSeconds, TurnRate));
			}
		}

		FVector MoveDir = GetMoveInputDirection();
		if (MoveDir.IsNearlyZero())
		{
			MoveDir = GetVelocity().GetSafeNormal2D();
		}
		float TargetDirMult = 1.0f;
		if (!MoveDir.IsNearlyZero())
		{
			const float Sideways = FMath::Abs(static_cast<float>(FVector::DotProduct(MoveDir, GetActorRightVector().GetSafeNormal2D())));
			const float SideAlpha = FMath::SmoothStep(0.35f, 0.85f, Sideways);
			TargetDirMult = FMath::Lerp(1.0f, StrafeMoveSpeedMultiplier, SideAlpha);
		}
		if (!FMath::IsNearlyEqual(CurrentDirectionalSpeedMultiplier, TargetDirMult, 0.001f))
		{
			CurrentDirectionalSpeedMultiplier = TargetDirMult;
			ApplySpeeds();
		}
	}

	if (IsAlive() && !bFlying && !bDodging && !bAttacking && GetCharacterMovement() && GetCharacterMovement()->IsMovingOnGround())
	{
		const float Speed2D = GetVelocity().Size2D();
		if (Speed2D > 40.0f)
		{
			FootstepDistance += Speed2D * DeltaSeconds;
			while (FootstepDistance >= 225.0f)
			{
				FootstepDistance -= 225.0f;
				GrimVaultAudio::PlayAtLocation(this, EGrimVaultSound::HeroFootstep, GetActorLocation() - FVector(0.0, 0.0, PlayerCapsuleHalfHeight),
					EGrimVaultAttenuation::Combat, 0.42f, 0.90f, 1.08f);
			}
		}
		else
		{
			FootstepDistance = 0.0f;
		}
	}
	else
	{
		FootstepDistance = 0.0f;
	}

	if (bAttacking && !bAttackHitApplied && AttackMontage)
	{
		const float Length = AttackMontage->GetPlayLength();
		if (AnimInstance && Length > 0.0f && (AnimInstance->Montage_GetPosition(AttackMontage) / Length) >= AttackHitFraction)
		{
			bAttackHitApplied = true;
			if (bCurrentAttackElemental)
			{
				PerformElementalStrikeHit();
			}
			else
			{
				PerformAttackHit();
			}
		}
	}

	const float BaseIntensity = CurrentWeapon ? CurrentWeapon->AttackLightIntensity : 0.0f;
	const float Intensity = BaseIntensity * (bCurrentAttackElemental ? 1.8f : 1.0f);
	WeaponLightFade = FMath::FInterpConstantTo(WeaponLightFade, bAttackEffectsOn ? 1.0f : 0.0f, DeltaSeconds,
		bAttackEffectsOn ? WeaponLightFadeIn : WeaponLightFadeOut);
	const bool bLit = WeaponLightFade > 0.0f && Intensity > 0.0f;
	WeaponLight->SetVisibility(bLit);
	if (!bLit)
	{
		return;
	}

	WeaponLightTime += DeltaSeconds;
	const float Flicker = CurrentWeapon ? CurrentWeapon->AttackLightFlicker : 1.0f;
	// Lightning jitters fast with sudden bright flashes; frost breathes with a steady icy shimmer.
	const float Jitter = FMath::PerlinNoise1D(WeaponLightTime * 40.0f);
	const float Flash = FMath::Max(0.0f, FMath::PerlinNoise1D(WeaponLightTime * 23.0f + 7.0f) - 0.2f);
	const float LightningMod = FMath::Max(0.2f, 0.65f + 0.35f * Jitter + Flash);
	const float SteadyMod = 0.9f + 0.1f * FMath::PerlinNoise1D(WeaponLightTime * 6.0f);
	WeaponLight->SetIntensity(Intensity * WeaponLightFade * FMath::Lerp(SteadyMod, LightningMod, Flicker));
}

void AGrimVaultCharacter::Attack(const FVector& Target)
{
	RequestAttack(Target, false);
}

void AGrimVaultCharacter::ElementalStrike(const FVector& Target)
{
	RequestAttack(Target, true);
}

void AGrimVaultCharacter::RequestAttack(const FVector& Target, bool bRequestElemental)
{
	if (!IsAlive())
	{
		return;
	}
	if (bDodging)
	{
		// Buffer the swing; FinishDodge fires it once the roll (and any chained roll) ends.
		if (!bFlying)
		{
			bAttackQueued = true;
			bQueuedAttackElemental = bRequestElemental;
			QueuedAttackTarget = Target;
		}
		return;
	}
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (bAttacking)
	{
		const float Length = AttackMontage ? AttackMontage->GetPlayLength() : 0.0f;
		if (AnimInstance && Length > 0.0f && AnimInstance->Montage_GetPosition(AttackMontage) / Length >= AttackBufferStart)
		{
			bAttackQueued = true;
			bQueuedAttackElemental = bRequestElemental;
			QueuedAttackTarget = Target;
		}
		return;
	}
	if (bFlying || !AnimInstance || !CurrentWeapon || !CurrentWeapon->AttackAnims.IsValidIndex(EnabledAttack))
	{
		return;
	}
	UAnimSequenceBase* Anim = CurrentWeapon->AttackAnims[EnabledAttack];
	if (!Anim)
	{
		return;
	}

	const bool bUseElemental = bRequestElemental && CanAffordElementalStrike();
	if (bUseElemental)
	{
		ModifyMana(-ElementalStrikeManaCost);
	}

	GetCharacterMovement()->StopMovementImmediately();
	FVector ToTarget = Target - GetActorLocation();
	ToTarget.Z = 0.0;
	if (!ToTarget.IsNearlyZero())
	{
		SetActorRotation(ToTarget.Rotation());
	}

	AttackMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
		Anim, FAnimSlotGroup::DefaultSlotName, 0.1f, 0.2f, CurrentWeapon->AttackPlayRate * Stats->GetAttackSpeed() * GetEmpowerAttackSpeedMult());
	bAttacking = AttackMontage != nullptr;
	bCurrentAttackElemental = bAttacking && bUseElemental;
	bAttackHitApplied = false;
	if (bAttacking)
	{
		SetAttackEffects(true);
		GrimVaultAudio::PlayAtLocation(this, EGrimVaultSound::HeroSwordSwing, GetActorLocation(), EGrimVaultAttenuation::Combat,
			bUseElemental ? 0.55f : 0.85f, 0.93f, 1.07f);
	}
}

void AGrimVaultCharacter::Dodge(const FVector& Target)
{
	if (bDodging)
	{
		if (!bFlying && IsAlive() && DodgeChainCount < MaxChainedDodges && DodgeMontage)
		{
			const UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
			const float Length = DodgeMontage->GetPlayLength();
			if (AnimInstance && Length > 0.0f && (AnimInstance->Montage_GetPosition(DodgeMontage) / Length) >= DodgeBufferStart)
			{
				bDodgeQueued = true;
				QueuedDodgeTarget = Target;
			}
		}
		return;
	}

	const UWorld* World = GetWorld();
	if (!bFlying && IsAlive() && DodgeAnim && World)
	{
		const double Remaining = NextDodgeAllowedTime - World->GetTimeSeconds();
		if (Remaining > 0.0)
		{
			if (Remaining <= DodgeCooldownBufferWindow)
			{
				bDodgeQueued = true;
				QueuedDodgeTarget = Target;
			}
			return;
		}
	}

	StartDodge(Target, false);
}

void AGrimVaultCharacter::StartDodge(const FVector& Target, bool bFromBuffer)
{
	const UWorld* World = GetWorld();
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (bDodging || bFlying || !IsAlive() || !DodgeAnim || !AnimInstance || !World)
	{
		return;
	}
	if (!bFromBuffer && World->GetTimeSeconds() < NextDodgeAllowedTime)
	{
		return;
	}
	bDodgeQueued = false;
	bPerfectDodgeRewarded = false;

	if (bAttacking)
	{
		bAttacking = false;
		bCurrentAttackElemental = false;
		bAttackQueued = false;
		bQueuedAttackElemental = false;
		SetAttackEffects(false);
		if (AttackMontage)
		{
			AnimInstance->Montage_Stop(0.08f, AttackMontage);
			AttackMontage = nullptr;
		}
	}

	FVector Dir = Target - GetActorLocation();
	Dir.Z = 0.0;
	DodgeDirection = Dir.SizeSquared() >= 100.0 ? Dir.GetSafeNormal() : GetActorForwardVector().GetSafeNormal2D();
	if (DodgeDirection.IsNearlyZero())
	{
		DodgeDirection = FVector::ForwardVector;
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->StopMovementImmediately();
	SavedMaxAcceleration = Movement->MaxAcceleration;
	Movement->bOrientRotationToMovement = false;
	Movement->MaxAcceleration = 25000.0f;
	SetActorRotation(FRotator(0.0f, DodgeDirection.Rotation().Yaw + DodgeAnimYawOffset, 0.0f));

	DodgeMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
		DodgeAnim, FAnimSlotGroup::DefaultSlotName, 0.08f, 0.15f, DodgePlayRate);
	if (!DodgeMontage)
	{
		DodgeChainCount = 0;
		FinishDodge(false);
		return;
	}
	DodgeChainCount = bFromBuffer ? (DodgeChainCount + 1) : 1;
	LastDodgeAlpha = 0.0f;
	FootstepDistance = 0.0f;
	bDodging = true;
	GrimVaultAudio::PlayAtLocation(this, EGrimVaultSound::HeroRollDodge, GetActorLocation(), EGrimVaultAttenuation::Combat, 0.78f, 0.94f, 1.06f);
}

void AGrimVaultCharacter::FinishDodge(bool bApplyCooldown)
{
	bDodging = false;
	DodgeMontage = nullptr;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->MaxAcceleration = SavedMaxAcceleration;
		ApplySpeeds();
	}

	if (bApplyCooldown && bDodgeQueued && !bFlying && IsAlive() && DodgeChainCount < MaxChainedDodges)
	{
		bDodgeQueued = false;
		const FVector NextTarget = QueuedDodgeTarget;
		StartDodge(NextTarget, true);
		return;
	}

	bDodgeQueued = false;
	DodgeChainCount = 0;
	if (bApplyCooldown)
	{
		if (const UWorld* World = GetWorld())
		{
			// A perfect dodge resets the cooldown, so the next roll stays instantly available.
			NextDodgeAllowedTime = bPerfectDodgeRewarded ? 0.0 : World->GetTimeSeconds() + GetDodgeCooldownDuration();
		}
		GrantEmpower(RollEmpowerWindow, RollEmpowerDamageMult, 1.0f);
	}

	if (bAttackQueued)
	{
		bAttackQueued = false;
		const bool bNextElemental = bQueuedAttackElemental;
		bQueuedAttackElemental = false;
		if (!bFlying && IsAlive())
		{
			RequestAttack(QueuedAttackTarget, bNextElemental);
		}
	}
}

bool AGrimVaultCharacter::IsDodgeInvulnerable() const
{
	if (!bDodging || !DodgeMontage)
	{
		return false;
	}
	const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const float Length = DodgeMontage->GetPlayLength();
	if (!AnimInstance || Length <= 0.0f)
	{
		return false;
	}
	const float Alpha = AnimInstance->Montage_GetPosition(DodgeMontage) / Length;
	return Alpha >= DodgeIFrameStart && Alpha <= DodgeIFrameEnd;
}

float AGrimVaultCharacter::GetDodgeCooldownRemaining() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.0f;
	}
	return FMath::Max(0.0f, static_cast<float>(NextDodgeAllowedTime - World->GetTimeSeconds()));
}

bool AGrimVaultCharacter::GetCursorGroundPoint(FVector& OutPoint) const
{
	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		return false;
	}
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (!PlayerController->GetMousePosition(MouseX, MouseY))
	{
		return false;
	}
	FVector RayOrigin;
	FVector RayDirection;
	if (!PlayerController->DeprojectScreenPositionToWorld(MouseX, MouseY, RayOrigin, RayDirection))
	{
		return false;
	}
	// A horizontal plane through the hero, not level geometry: walls and doors must not bend the aim.
	if (FMath::Abs(RayDirection.Z) < UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}
	const double Distance = (GetActorLocation().Z - RayOrigin.Z) / RayDirection.Z;
	if (Distance < 0.0)
	{
		return false;
	}
	OutPoint = RayOrigin + RayDirection * Distance;
	return true;
}

FVector AGrimVaultCharacter::GetStickDirection(const FKey& XKey, const FKey& YKey) const
{
	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		return FVector::ZeroVector;
	}
	const float X = PlayerController->GetInputAnalogKeyState(XKey);
	const float Y = PlayerController->GetInputAnalogKeyState(YKey);
	if (FMath::Square(X) + FMath::Square(Y) < FMath::Square(GamepadDeadZone))
	{
		return FVector::ZeroVector;
	}
	// Same mapping as WASD: stick up walks "up" the screen.
	const FRotationMatrix RotMatrix(FRotator(0.0f, CameraRotation.Yaw, 0.0f));
	return (RotMatrix.GetUnitAxis(EAxis::X) * Y + RotMatrix.GetUnitAxis(EAxis::Y) * X).GetSafeNormal2D();
}

bool AGrimVaultCharacter::IsGamepadAiming() const
{
	const AGrimVaultPlayerController* PlayerController = Cast<AGrimVaultPlayerController>(GetController());
	return PlayerController && PlayerController->IsUsingGamepad()
		&& !GetStickDirection(EKeys::Gamepad_RightX, EKeys::Gamepad_RightY).IsNearlyZero();
}

bool AGrimVaultCharacter::GetAimPoint(FVector& OutPoint) const
{
	const AGrimVaultPlayerController* PlayerController = Cast<AGrimVaultPlayerController>(GetController());
	if (!PlayerController || !PlayerController->IsUsingGamepad())
	{
		return GetCursorGroundPoint(OutPoint);
	}
	// Right stick aims; without it the hero faces where the left stick walks.
	FVector Dir = GetStickDirection(EKeys::Gamepad_RightX, EKeys::Gamepad_RightY);
	if (Dir.IsNearlyZero())
	{
		Dir = GetMoveInputDirection();
	}
	if (Dir.IsNearlyZero())
	{
		return false;
	}
	OutPoint = GetActorLocation() + Dir * 1000.0;
	return true;
}

FVector AGrimVaultCharacter::FindAttackTarget() const
{
	return FindTargetInCone(AutoAimRange, AutoAimHalfAngle, 190.0f);
}

FVector AGrimVaultCharacter::FindElementalStrikeTarget() const
{
	return FindTargetInCone(ElementalStrikeRange, 22.0f, 0.0f);
}

FVector AGrimVaultCharacter::FindTargetInCone(float Range, float HalfAngleDeg, float CloseSnapRadius) const
{
	const FVector HeroLoc = GetActorLocation();
	// Aim at the cursor; the hero's own facing lags behind it while turning.
	FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	FVector CursorPoint;
	if (GetAimPoint(CursorPoint))
	{
		const FVector ToCursor = (CursorPoint - HeroLoc).GetSafeNormal2D();
		if (!ToCursor.IsNearlyZero())
		{
			Forward2D = ToCursor;
		}
	}
	if (Forward2D.IsNearlyZero())
	{
		Forward2D = FVector::ForwardVector;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return HeroLoc + Forward2D * 10000.0;
	}

	const double CosHalfAngle = FMath::Cos(FMath::DegreesToRadians(HalfAngleDeg));
	const FVector TraceStart = HeroLoc + FVector(0.0, 0.0, 40.0);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(FindTargetInCone), false);
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}

	double BestDist = TNumericLimits<double>::Max();
	FVector BestTarget = HeroLoc + Forward2D * 10000.0;

	for (TActorIterator<AGrimVaultEnemy> It(World); It; ++It)
	{
		const AGrimVaultEnemy* Enemy = *It;
		if (!Enemy || Enemy->IsDead())
		{
			continue;
		}
		FVector ToEnemy = Enemy->GetActorLocation() - HeroLoc;
		ToEnemy.Z = 0.0;
		const double Dist = ToEnemy.Size();
		if (Dist > Range)
		{
			continue;
		}
		if (Dist > CloseSnapRadius && Dist > UE_KINDA_SMALL_NUMBER
			&& FVector::DotProduct(Forward2D, ToEnemy / Dist) < CosHalfAngle)
		{
			continue;
		}
		const FVector TraceEnd = Enemy->GetActorLocation() + FVector(0.0, 0.0, 40.0);
		if (IsBlockedByClosedDoor(World, TraceStart, TraceEnd))
		{
			continue;
		}
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Query))
		{
			continue;
		}
		if (Dist < BestDist)
		{
			BestDist = Dist;
			BestTarget = Enemy->GetActorLocation();
		}
	}
	return BestTarget;
}

FVector AGrimVaultCharacter::GetMoveInputDirection() const
{
	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (!PlayerController)
	{
		return FVector::ZeroVector;
	}
	const float ForwardInput = (PlayerController->IsInputKeyDown(EKeys::W) ? 1.0f : 0.0f)
		- (PlayerController->IsInputKeyDown(EKeys::S) ? 1.0f : 0.0f);
	const float RightInput = (PlayerController->IsInputKeyDown(EKeys::D) ? 1.0f : 0.0f)
		- (PlayerController->IsInputKeyDown(EKeys::A) ? 1.0f : 0.0f);
	if (FMath::IsNearlyZero(ForwardInput) && FMath::IsNearlyZero(RightInput))
	{
		return GetStickDirection(EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY);
	}
	const FRotator Yaw(0.0f, CameraRotation.Yaw, 0.0f);
	const FRotationMatrix RotMatrix(Yaw);
	const FVector Dir = RotMatrix.GetUnitAxis(EAxis::X) * ForwardInput + RotMatrix.GetUnitAxis(EAxis::Y) * RightInput;
	return Dir.GetSafeNormal2D();
}

void AGrimVaultCharacter::PerformAttackHit()
{
	UWorld* World = GetWorld();
	const float Damage = GetDamage();
	if (!World || Damage <= 0.0f)
	{
		return;
	}

	const FVector HeroLoc = GetActorLocation();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const double CosHalfArc = FMath::Cos(FMath::DegreesToRadians(AttackArcHalfAngle));
	const FVector TraceStart = HeroLoc + FVector(0.0, 0.0, 40.0);

	FCollisionQueryParams Query(SCENE_QUERY_STAT(HeroAttackHit), false);
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}

	bool bHitAny = false;
	bool bHitCrit = false;
	FVector HitLoc = HeroLoc;

	for (TActorIterator<AGrimVaultEnemy> It(World); It; ++It)
	{
		AGrimVaultEnemy* Enemy = *It;
		if (!Enemy || Enemy->IsDead())
		{
			continue;
		}

		FVector ToEnemy = Enemy->GetActorLocation() - HeroLoc;
		ToEnemy.Z = 0.0;
		const double Dist = ToEnemy.Size();
		const float EnemyRadius = Enemy->GetCapsuleComponent() ? Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() : 84.0f;
		const double EffectiveReach = AttackReach + FMath::Max(0.0, static_cast<double>(EnemyRadius) - 84.0);
		if (Dist > EffectiveReach)
		{
			continue;
		}
		if (Dist > 190.0 && FVector::DotProduct(Forward2D, ToEnemy / Dist) < CosHalfArc)
		{
			continue;
		}

		const FVector TraceEnd = Enemy->GetActorLocation() + FVector(0.0, 0.0, 40.0);
		if (IsBlockedByClosedDoor(World, TraceStart, TraceEnd))
		{
			continue;
		}

		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Query))
		{
			continue;
		}

		bool bCrit = false;
		const float HitDamage = RollHitDamage(bCrit);
		if (!bHitAny)
		{
			HitLoc = Enemy->GetActorLocation();
			bHitAny = true;
		}
		bHitCrit |= bCrit;
		Enemy->ApplyDamage(HitDamage, this, bCrit);
		UE_LOG(LogTemp, Log, TEXT("Hero hit %s for %.1f damage%s (Life: %.1f / %.1f)"),
			*Enemy->GetDisplayName().ToString(), HitDamage, bCrit ? TEXT(" (CRIT)") : TEXT(""), Enemy->GetHealth(), Enemy->GetMaxHealth());
	}

	if (bHitAny)
	{
		GrimVaultAudio::PlayAtLocation(this, EGrimVaultSound::HeroSwordHit, HitLoc, EGrimVaultAttenuation::Combat,
			bHitCrit ? 1.0f : 0.85f, bHitCrit ? 1.04f : 0.94f, bHitCrit ? 1.12f : 1.04f);
	}
}

void AGrimVaultCharacter::PerformElementalStrikeHit()
{
	UWorld* World = GetWorld();
	const float BaseWaveDamage = GetElementalStrikeDamage() * GetEmpowerDamageMult();
	if (!World || BaseWaveDamage <= 0.0f)
	{
		return;
	}

	const FVector Direction = GetActorForwardVector().GetSafeNormal2D();
	const FTransform SpawnTransform(Direction.Rotation(), GetActorLocation());
	if (AGrimVaultElementalStrikeWave* Wave = World->SpawnActorDeferred<AGrimVaultElementalStrikeWave>(
		AGrimVaultElementalStrikeWave::StaticClass(), SpawnTransform, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Wave->Configure(this, Direction, BaseWaveDamage, ElementalStrikeRange, ElementalStrikeHalfAngle, ElementalStrikeDuration);
		Wave->FinishSpawning(SpawnTransform);
	}
	GrimVaultAudio::Play2D(this, EGrimVaultSound::HeroElementalStrike, 0.85f, 0.96f, 1.04f);
}

void AGrimVaultCharacter::OnMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage == AttackMontage)
	{
		if (!bInterrupted && !bAttackHitApplied && !bDodging)
		{
			bAttackHitApplied = true;
			if (bCurrentAttackElemental)
			{
				PerformElementalStrikeHit();
			}
			else
			{
				PerformAttackHit();
			}
		}
		bAttacking = false;
		bCurrentAttackElemental = false;
		AttackMontage = nullptr;
		SetAttackEffects(false);
		if (bAttackQueued)
		{
			bAttackQueued = false;
			const bool bNextElemental = bQueuedAttackElemental;
			bQueuedAttackElemental = false;
			if (!bDodging && IsAlive())
			{
				RequestAttack(QueuedAttackTarget, bNextElemental);
			}
		}
	}
	else if (Montage == DodgeMontage)
	{
		if (bInterrupted)
		{
			bDodgeQueued = false;
		}
		FinishDodge(true);
	}
}

void AGrimVaultCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	CreateInput();
	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		PlayerController->SetAudioListenerOverride(CameraArm, FVector::ZeroVector, FRotator::ZeroRotator);
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(InputContext, 0);
		}
	}
}

void AGrimVaultCharacter::CreateInput()
{
	if (InputContext)
	{
		return;
	}

	auto MakeAction = [this](EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(this);
		Action->ValueType = Type;
		return Action;
	};
	MoveAction = MakeAction(EInputActionValueType::Axis2D);
	VerticalAction = MakeAction(EInputActionValueType::Axis1D);
	ZoomAction = MakeAction(EInputActionValueType::Axis1D);
	FlyAction = MakeAction(EInputActionValueType::Boolean);
	OverviewAction = MakeAction(EInputActionValueType::Boolean);
	ReloadAction = MakeAction(EInputActionValueType::Boolean);

	InputContext = NewObject<UInputMappingContext>(this);

	// Move: X = right, Y = forward. Swizzle turns a key's X value into Y.
	auto MapMove = [this](FKey Key, bool bForwardAxis, bool bNegative)
	{
		FEnhancedActionKeyMapping& Mapping = InputContext->MapKey(MoveAction, Key);
		if (bForwardAxis)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));
		}
		if (bNegative)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(this));
		}
	};
	MapMove(EKeys::W, true, false);
	MapMove(EKeys::S, true, true);
	MapMove(EKeys::D, false, false);
	MapMove(EKeys::A, false, true);

	// Xbox layout: left stick walks (X = right, Y = up, like the keys above); the right stick aims,
	// Elemental Strike is RT, Sword Attack is X, Roll Dodge is B.
	UInputModifierDeadZone* StickDeadZone = NewObject<UInputModifierDeadZone>(this);
	StickDeadZone->LowerThreshold = GamepadDeadZone;
	InputContext->MapKey(MoveAction, EKeys::Gamepad_Left2D).Modifiers.Add(StickDeadZone);

	InputContext->MapKey(VerticalAction, EKeys::E);
	InputContext->MapKey(VerticalAction, EKeys::Q).Modifiers.Add(NewObject<UInputModifierNegate>(this));
	InputContext->MapKey(VerticalAction, EKeys::Gamepad_DPad_Right);
	InputContext->MapKey(VerticalAction, EKeys::Gamepad_DPad_Left).Modifiers.Add(NewObject<UInputModifierNegate>(this));
	InputContext->MapKey(ZoomAction, EKeys::MouseWheelAxis);
	// A held D-pad key fires every frame, so scale it down to a gentle zoom.
	UInputModifierScalar* DPadZoomScale = NewObject<UInputModifierScalar>(this);
	DPadZoomScale->Scalar = FVector(0.1);
	InputContext->MapKey(ZoomAction, EKeys::Gamepad_DPad_Up).Modifiers.Add(DPadZoomScale);
	UInputModifierScalar* DPadZoomOutScale = NewObject<UInputModifierScalar>(this);
	DPadZoomOutScale->Scalar = FVector(-0.1);
	InputContext->MapKey(ZoomAction, EKeys::Gamepad_DPad_Down).Modifiers.Add(DPadZoomOutScale);
	InputContext->MapKey(FlyAction, EKeys::F);
	InputContext->MapKey(FlyAction, EKeys::Gamepad_FaceButton_Top);
	InputContext->MapKey(OverviewAction, EKeys::M);
	InputContext->MapKey(OverviewAction, EKeys::Gamepad_Special_Left);
	InputContext->MapKey(ReloadAction, EKeys::R);
}

void AGrimVaultCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	CreateInput();
	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(PlayerInputComponent);
	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AGrimVaultCharacter::Move);
	Input->BindAction(VerticalAction, ETriggerEvent::Triggered, this, &AGrimVaultCharacter::MoveVertical);
	Input->BindAction(ZoomAction, ETriggerEvent::Triggered, this, &AGrimVaultCharacter::Zoom);
	Input->BindAction(FlyAction, ETriggerEvent::Started, this, &AGrimVaultCharacter::ToggleFly);
	Input->BindAction(OverviewAction, ETriggerEvent::Started, this, &AGrimVaultCharacter::ToggleOverview);
	Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &AGrimVaultCharacter::ReloadLevel);
}

void AGrimVaultCharacter::Move(const FInputActionValue& Value)
{
	if (!IsAlive() || bAttacking || bDodging)
	{
		return;
	}
	// Directions follow the camera, so W walks "up" the screen.
	const FVector2D Axis = Value.Get<FVector2D>();
	const FRotator Yaw(0.0f, CameraRotation.Yaw, 0.0f);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
}

void AGrimVaultCharacter::MoveVertical(const FInputActionValue& Value)
{
	if (bFlying)
	{
		AddMovementInput(FVector::UpVector, Value.Get<float>());
	}
}

void AGrimVaultCharacter::Zoom(const FInputActionValue& Value)
{
	if (!bOverview)
	{
		ArmLength = FMath::Clamp(ArmLength - Value.Get<float>() * 150.0f, MinArmLength, MaxArmLength);
		ApplyCamera();
	}
}

void AGrimVaultCharacter::ToggleFly()
{
	bDodgeQueued = false;
	DodgeChainCount = 0;
	if (bDodging)
	{
		if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance(); AnimInstance && DodgeMontage)
		{
			AnimInstance->Montage_Stop(0.05f, DodgeMontage);
		}
		FinishDodge(false);
	}
	bFlying = !bFlying;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (bFlying)
	{
		SetActorEnableCollision(false);
		Movement->SetMovementMode(MOVE_Flying);
	}
	else
	{
		// Landing inside a wall would trap the pawn, so look for a free spot nearby first.
		FVector Location = GetActorLocation();
		FRotator Rotation = GetActorRotation();
		SetActorEnableCollision(true);
		if (GetWorld()->FindTeleportSpot(this, Location, Rotation))
		{
			SetActorLocation(Location);
		}
		Movement->SetMovementMode(MOVE_Falling);
	}
	ApplySpeeds();
}

void AGrimVaultCharacter::ToggleOverview()
{
	bOverview = !bOverview;
	ApplyCamera();
}

void AGrimVaultCharacter::ReloadLevel()
{
	if (AGrimVaultGameModeBase* GameMode = GetWorld()->GetAuthGameMode<AGrimVaultGameModeBase>())
	{
		GameMode->RebuildDungeon(this);
	}
}

void AGrimVaultCharacter::ApplySpeeds()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		return;
	}
	const float BaseGroundSpeed = BaseWalkSpeed;
	const float EffectiveGroundSpeed = ComputeEffectiveGroundSpeed(BaseGroundSpeed);
	Movement->MaxWalkSpeed = EffectiveGroundSpeed * CurrentDirectionalSpeedMultiplier;
	if (!bDodging)
	{
		const float AccelScale = BaseGroundSpeed > 0.0f ? FMath::Max(1.0f, EffectiveGroundSpeed / BaseGroundSpeed) : 1.0f;
		Movement->MaxAcceleration = BaseMaxAcceleration * AccelScale;
		Movement->BrakingDecelerationWalking = BaseBrakingDeceleration * AccelScale;
	}
	Movement->MaxFlySpeed = FlySpeed;
}

void AGrimVaultCharacter::ApplyCamera()
{
	CameraArm->SetRelativeRotation(bOverview ? OverviewRotation : CameraRotation);
	CameraArm->TargetArmLength = bOverview ? OverviewArmLength : ArmLength;
}
