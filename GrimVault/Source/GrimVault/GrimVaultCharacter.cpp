// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GrimVaultGameModeBase.h"
#include "GrimVaultPlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float WalkSpeed = 600.0f;
	constexpr float RunSpeed = 1400.0f;
	constexpr float FlySpeed = 1500.0f;
	constexpr float FastFlySpeed = 4000.0f;
	constexpr float MinArmLength = 800.0f;
	constexpr float MaxArmLength = 3000.0f;
	constexpr float OverviewArmLength = 14000.0f;

	// Isometric view: looking down at 55 degrees, rotated 45 degrees so the grid reads as diamonds.
	const FRotator CameraRotation(-55.0f, 45.0f, 0.0f);
	const FRotator OverviewRotation(-85.0f, 45.0f, 0.0f);

	// On-screen message keys, so each line is replaced instead of stacking.
	constexpr int32 HelpMessageKey = 1001;
	constexpr int32 StatusMessageKey = 1002;
}

AGrimVaultCharacter::AGrimVaultCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize(42.0f, 96.0f);

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.0f, 720.0f, 0.0f);
	Movement->JumpZVelocity = 600.0f;
	Movement->AirControl = 0.4f;
	Movement->MaxWalkSpeed = WalkSpeed;
	Movement->MaxFlySpeed = FlySpeed;
	Movement->BrakingDecelerationFlying = 6000.0f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// A cylinder the size of the capsule, and a small block showing which way the body faces.
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(GetCapsuleComponent());
	Body->SetStaticMesh(CylinderMesh.Object);
	Body->SetRelativeScale3D(FVector(0.84f, 0.84f, 1.92f));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Nose = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Nose"));
	Nose->SetupAttachment(GetCapsuleComponent());
	Nose->SetStaticMesh(CubeMesh.Object);
	Nose->SetRelativeLocation(FVector(45.0f, 0.0f, 50.0f));
	Nose->SetRelativeScale3D(FVector(0.3f, 0.2f, 0.2f));
	Nose->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Candle-warm lantern just above the head and below the 250 uu wall tops, so it lights the
	// wall faces around the hero and walls cast shadows away from it.
	Lantern = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lantern"));
	Lantern->SetupAttachment(GetCapsuleComponent());
	Lantern->SetRelativeLocation(FVector(0.0f, 0.0f, 120.0f));
	Lantern->SetIntensityUnits(ELightUnits::Candelas);
	Lantern->SetIntensity(40.0f);
	Lantern->SetAttenuationRadius(1400.0f);
	Lantern->SetUseTemperature(true);
	Lantern->SetTemperature(2300.0f);
	Lantern->SetSourceRadius(8.0f);
	Lantern->SetCastShadows(true);
	// The body would otherwise throw a dark disc on the floor right under the light.
	Body->SetCastShadow(false);
	Nose->SetCastShadow(false);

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
}

void AGrimVaultCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(HelpMessageKey, 1.0e6f, FColor::White,
			TEXT("Left click / hold: move | WASD move | Shift fast | Space jump | Wheel zoom\n")
			TEXT("F fly / walk (fly passes through walls) | Q/E down/up while flying\n")
			TEXT("M top-down overview | R reload level file and return to start"));
	}
	ShowStatus();
}

void AGrimVaultCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	CreateInput();
	if (const APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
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
	JumpAction = MakeAction(EInputActionValueType::Boolean);
	FastAction = MakeAction(EInputActionValueType::Boolean);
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

	InputContext->MapKey(VerticalAction, EKeys::E);
	InputContext->MapKey(VerticalAction, EKeys::Q).Modifiers.Add(NewObject<UInputModifierNegate>(this));
	InputContext->MapKey(ZoomAction, EKeys::MouseWheelAxis);
	InputContext->MapKey(JumpAction, EKeys::SpaceBar);
	InputContext->MapKey(FastAction, EKeys::LeftShift);
	InputContext->MapKey(FlyAction, EKeys::F);
	InputContext->MapKey(OverviewAction, EKeys::M);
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
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	Input->BindAction(FastAction, ETriggerEvent::Started, this, &AGrimVaultCharacter::StartFast);
	Input->BindAction(FastAction, ETriggerEvent::Completed, this, &AGrimVaultCharacter::StopFast);
	Input->BindAction(FlyAction, ETriggerEvent::Started, this, &AGrimVaultCharacter::ToggleFly);
	Input->BindAction(OverviewAction, ETriggerEvent::Started, this, &AGrimVaultCharacter::ToggleOverview);
	Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &AGrimVaultCharacter::ReloadLevel);
}

void AGrimVaultCharacter::Move(const FInputActionValue& Value)
{
	// The keyboard takes over from a click-to-move path.
	if (AGrimVaultPlayerController* PlayerController = Cast<AGrimVaultPlayerController>(GetController()))
	{
		PlayerController->CancelPath();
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

void AGrimVaultCharacter::StartFast()
{
	bFast = true;
	ApplySpeeds();
}

void AGrimVaultCharacter::StopFast()
{
	bFast = false;
	ApplySpeeds();
}

void AGrimVaultCharacter::ToggleFly()
{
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
	ShowStatus();
}

void AGrimVaultCharacter::ToggleOverview()
{
	bOverview = !bOverview;
	ApplyCamera();
	ShowStatus();
}

void AGrimVaultCharacter::ReloadLevel()
{
	if (AGrimVaultPlayerController* PlayerController = Cast<AGrimVaultPlayerController>(GetController()))
	{
		PlayerController->CancelPath();
	}
	if (AGrimVaultGameModeBase* GameMode = GetWorld()->GetAuthGameMode<AGrimVaultGameModeBase>())
	{
		GameMode->RebuildDungeon(this);
	}
}

void AGrimVaultCharacter::ApplySpeeds()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxWalkSpeed = bFast ? RunSpeed : WalkSpeed;
	Movement->MaxFlySpeed = bFast ? FastFlySpeed : FlySpeed;
}

void AGrimVaultCharacter::ApplyCamera()
{
	CameraArm->SetRelativeRotation(bOverview ? OverviewRotation : CameraRotation);
	CameraArm->TargetArmLength = bOverview ? OverviewArmLength : ArmLength;
}

void AGrimVaultCharacter::ShowStatus() const
{
	if (GEngine)
	{
		const FString Status = FString::Printf(TEXT("Mode: %s%s"),
			bFlying ? TEXT("FLY") : TEXT("WALK"), bOverview ? TEXT(" | overview") : TEXT(""));
		GEngine->AddOnScreenDebugMessage(StatusMessageKey, 1.0e6f, FColor::Yellow, Status);
	}
}
