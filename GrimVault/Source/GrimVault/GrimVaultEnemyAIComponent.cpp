// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultEnemyAIComponent.h"

#include "DrawDebugHelpers.h"
#include "DungeonLevelActor.h"
#include "DungeonPathfinder.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultDoor.h"
#include "GrimVaultEnemy.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	bool GEnemyAIDebugDraw = false;

	const TCHAR* StateName(EGrimVaultEnemyState State)
	{
		switch (State)
		{
		case EGrimVaultEnemyState::Idle: return TEXT("Idle");
		case EGrimVaultEnemyState::Chasing: return TEXT("Chasing");
		case EGrimVaultEnemyState::Attacking: return TEXT("Attacking");
		case EGrimVaultEnemyState::Returning: return TEXT("Returning");
		case EGrimVaultEnemyState::Dead: return TEXT("Dead");
		default: return TEXT("Unknown");
		}
	}
}

void UGrimVaultEnemyAIComponent::SetDebugDrawEnabled(bool bEnabled)
{
	GEnemyAIDebugDraw = bEnabled;
}

bool UGrimVaultEnemyAIComponent::IsDebugDrawEnabled()
{
	return GEnemyAIDebugDraw;
}

UGrimVaultEnemyAIComponent::UGrimVaultEnemyAIComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UGrimVaultEnemyAIComponent::Initialize(const ADungeonLevelActor* InDungeon, const FVector& InHomeLocation, const FRotator& InHomeRotation)
{
	Dungeon = InDungeon;
	HomeLocation = InHomeLocation;
	HomeRotation = InHomeRotation;
	bInitialized = true;
}

void UGrimVaultEnemyAIComponent::BeginPlay()
{
	Super::BeginPlay();

	// Stagger perception checks across enemies so they do not all trace on the same frame.
	PerceptionTimer = FMath::FRandRange(0.0f, Config.PerceptionInterval);

	if (!bInitialized)
	{
		if (const AActor* Owner = GetOwner())
		{
			HomeLocation = Owner->GetActorLocation();
			HomeRotation = Owner->GetActorRotation();
		}
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<ADungeonLevelActor> It(World); It; ++It)
			{
				Dungeon = *It;
				break;
			}
		}
		bInitialized = true;
	}
}

void UGrimVaultEnemyAIComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AGrimVaultEnemy* Owner = Cast<AGrimVaultEnemy>(GetOwner());
	if (!Owner || Owner->IsDead())
	{
		return;
	}

	if (AttackCooldownRemaining > 0.0f)
	{
		AttackCooldownRemaining = FMath::Max(0.0f, AttackCooldownRemaining - DeltaTime);
	}

	switch (State)
	{
	case EGrimVaultEnemyState::Idle:
		TickIdle(DeltaTime);
		break;
	case EGrimVaultEnemyState::Chasing:
		TickChasing(DeltaTime);
		break;
	case EGrimVaultEnemyState::Attacking:
		TickAttacking(DeltaTime);
		break;
	case EGrimVaultEnemyState::Returning:
		TickReturning(DeltaTime);
		break;
	case EGrimVaultEnemyState::Dead:
		break;
	}

	if (State == EGrimVaultEnemyState::Chasing || State == EGrimVaultEnemyState::Returning)
	{
		const float Speed2D = Owner->GetVelocity().Size2D();
		if (Speed2D > 40.0f)
		{
			FootstepDistance += Speed2D * DeltaTime;
			while (FootstepDistance >= 240.0f)
			{
				FootstepDistance -= 240.0f;
				Owner->OnFootstep();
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

	if (GEnemyAIDebugDraw)
	{
		DrawDebugInfo();
	}
}

void UGrimVaultEnemyAIComponent::NotifyDamaged(AActor* InstigatorActor)
{
	// Attacking already has a target. Switching to Chasing here would move the enemy while the
	// full-body attack montage still plays; NotifyAttackFinished picks the next state.
	if (State == EGrimVaultEnemyState::Dead || State == EGrimVaultEnemyState::Attacking || bHardLeash)
	{
		return;
	}

	if (const AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(InstigatorActor))
	{
		if (Hero->IsAlive() && !Hero->IsFlying())
		{
			StartChasing(Hero);
			return;
		}
	}

	if (const AGrimVaultCharacter* Player = FindPlayerTarget())
	{
		StartChasing(Player);
	}
}

void UGrimVaultEnemyAIComponent::NotifyAttackFinished()
{
	if (State == EGrimVaultEnemyState::Dead)
	{
		return;
	}

	AttackCooldownRemaining = Config.AttackCooldown;
	const AGrimVaultCharacter* Target = CurrentTarget.Get();
	const AActor* Owner = GetOwner();
	if (!Owner || !Target || !Target->IsAlive() || Target->IsFlying())
	{
		StartReturning(false, TEXT("TargetInvalid"));
		return;
	}

	const double DistToTarget = FVector::Dist2D(Owner->GetActorLocation(), Target->GetActorLocation());
	const double DistFromHome = FVector::Dist2D(Owner->GetActorLocation(), HomeLocation);
	if (DistFromHome > Config.HardLeashDistance)
	{
		StartReturning(true, TEXT("HardLeash"));
		return;
	}
	if (DistToTarget > Config.LoseAggroRadius)
	{
		StartReturning(false, TEXT("LoseAggroRadius"));
		return;
	}
	if (DistFromHome > Config.MaxLeashDistance && (DistToTarget > Config.AggroRadius * 0.6f || !HasLineOfSight(Target)))
	{
		StartReturning(true, TEXT("MaxLeash"));
		return;
	}

	StartChasing(Target);
}

void UGrimVaultEnemyAIComponent::NotifyDied()
{
	EnterState(EGrimVaultEnemyState::Dead);
	CurrentTarget.Reset();
	Path.Reset();
	PathIndex = 0;
	SetComponentTickEnabled(false);
}

void UGrimVaultEnemyAIComponent::EnterState(EGrimVaultEnemyState NewState)
{
	State = NewState;
}

void UGrimVaultEnemyAIComponent::TickIdle(float DeltaTime)
{
	AGrimVaultEnemy* Owner = CastChecked<AGrimVaultEnemy>(GetOwner());
	Owner->GetCharacterMovement()->MaxWalkSpeed = Owner->GetWalkSpeed();

	const FRotator CurrentRot = Owner->GetActorRotation();
	const FRotator TargetRot(0.0f, HomeRotation.Yaw, 0.0f);
	if (!FMath::IsNearlyEqual(CurrentRot.Yaw, TargetRot.Yaw, 1.0f))
	{
		Owner->SetActorRotation(FMath::RInterpTo(CurrentRot, TargetRot, DeltaTime, 5.0f));
	}

	PerceptionTimer -= DeltaTime;
	if (PerceptionTimer > 0.0f)
	{
		return;
	}
	PerceptionTimer = Config.PerceptionInterval;

	if (const AGrimVaultCharacter* Player = FindPlayerTarget(); Player && CanDetectPlayer(Player))
	{
		StartChasing(Player);
	}
}

void UGrimVaultEnemyAIComponent::TickChasing(float DeltaTime)
{
	AGrimVaultEnemy* Owner = CastChecked<AGrimVaultEnemy>(GetOwner());
	Owner->GetCharacterMovement()->MaxWalkSpeed = Owner->GetChaseSpeed();

	const AGrimVaultCharacter* Target = CurrentTarget.Get();
	if (!Target || !Target->IsAlive() || Target->IsFlying())
	{
		StartReturning(false, TEXT("TargetInvalid"));
		return;
	}

	const FVector OwnerLoc = Owner->GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();
	const double DistToTarget = FVector::Dist2D(OwnerLoc, TargetLoc);
	const double DistFromHome = FVector::Dist2D(OwnerLoc, HomeLocation);

	if (DistFromHome > Config.HardLeashDistance)
	{
		StartReturning(true, TEXT("HardLeash"));
		return;
	}
	if (DistToTarget > Config.LoseAggroRadius)
	{
		StartReturning(false, TEXT("LoseAggroRadius"));
		return;
	}

	PerceptionTimer -= DeltaTime;
	if (PerceptionTimer <= 0.0f)
	{
		PerceptionTimer = Config.PerceptionInterval;
		bHasLOS = HasLineOfSight(Target);
		bTargetAware = bHasLOS || HasCloseAwareness(Target, Config.CloseChaseRadius);
	}

	if (DistFromHome > Config.MaxLeashDistance && (DistToTarget > Config.AggroRadius * 0.6f || !bHasLOS))
	{
		StartReturning(true, TEXT("MaxLeash"));
		return;
	}

	if (bTargetAware)
	{
		LastKnownTargetLocation = TargetLoc;
		TimeSinceLastSeen = 0.0f;
		TimeAtLastKnown = 0.0f;
	}
	else
	{
		TimeSinceLastSeen += DeltaTime;
		if (TimeSinceLastSeen >= Config.LoseSightDuration)
		{
			StartReturning(false, TEXT("LostSight"));
			return;
		}
	}

	if (bHasLOS && DistToTarget <= Config.AttackRange)
	{
		Path.Reset();
		PathIndex = 0;
		Owner->GetCharacterMovement()->StopMovementImmediately();

		if (AttackCooldownRemaining <= 0.0f)
		{
			EnterState(EGrimVaultEnemyState::Attacking);
			Owner->StartAttack(const_cast<AGrimVaultCharacter*>(Target));
			return;
		}

		FaceLocation(TargetLoc, DeltaTime);
		return;
	}

	if (!bTargetAware && FVector::Dist2D(OwnerLoc, LastKnownTargetLocation) <= Config.ArriveDistance)
	{
		// Refresh perception right at the last known spot before deciding the player is gone.
		bHasLOS = HasLineOfSight(Target);
		bTargetAware = bHasLOS || HasCloseAwareness(Target, Config.CloseChaseRadius);
		if (bTargetAware)
		{
			LastKnownTargetLocation = TargetLoc;
			TimeSinceLastSeen = 0.0f;
			TimeAtLastKnown = 0.0f;
		}
		else
		{
			Owner->GetCharacterMovement()->StopMovementImmediately();
			FaceLocation(TargetLoc, DeltaTime);
			TimeAtLastKnown += DeltaTime;
			if (TimeAtLastKnown >= 1.0f)
			{
				StartReturning(false, TEXT("LostAtLastKnown"));
			}
			return;
		}
	}

	const FVector MoveGoal = bTargetAware ? TargetLoc : LastKnownTargetLocation;
	MoveToward(MoveGoal, DeltaTime, Dungeon.IsValid());
}

void UGrimVaultEnemyAIComponent::TickAttacking(float DeltaTime)
{
	AGrimVaultEnemy* Owner = CastChecked<AGrimVaultEnemy>(GetOwner());
	if (const AGrimVaultCharacter* Target = CurrentTarget.Get())
	{
		const float TurnRate = Owner->GetAttackTurnRate();
		if (TurnRate > 0.0f)
		{
			FaceLocation(Target->GetActorLocation(), DeltaTime, TurnRate);
		}
	}

	if (!Owner->IsAttacking())
	{
		NotifyAttackFinished();
	}
}

void UGrimVaultEnemyAIComponent::TickReturning(float DeltaTime)
{
	AGrimVaultEnemy* Owner = CastChecked<AGrimVaultEnemy>(GetOwner());
	if (!Config.bReturnToHome)
	{
		Owner->GetCharacterMovement()->StopMovementImmediately();
		bHardLeash = false;
		EnterState(EGrimVaultEnemyState::Idle);
		return;
	}

	Owner->GetCharacterMovement()->MaxWalkSpeed = Owner->GetWalkSpeed();
	TimeInReturning += DeltaTime;

	const FVector OwnerLoc = Owner->GetActorLocation();
	const double DistFromHome = FVector::Dist2D(OwnerLoc, HomeLocation);
	if (DistFromHome <= Config.ArriveDistance || (TimeInReturning > 10.0f && DistFromHome <= Config.ArriveDistance * 2.5f))
	{
		Owner->GetCharacterMovement()->StopMovementImmediately();
		Path.Reset();
		PathIndex = 0;
		bHardLeash = false;
		EnterState(EGrimVaultEnemyState::Idle);
		return;
	}

	if (bHardLeash && DistFromHome <= Config.MaxLeashDistance * 0.45f)
	{
		bHardLeash = false;
	}

	PerceptionTimer -= DeltaTime;
	if (PerceptionTimer <= 0.0f)
	{
		PerceptionTimer = Config.PerceptionInterval;
		if (!bHardLeash)
		{
			if (const AGrimVaultCharacter* Player = FindPlayerTarget())
			{
				const bool bCloseReaggro = FVector::Dist2D(OwnerLoc, Player->GetActorLocation()) <= Config.ProximityAggroRadius && HasLineOfSight(Player);
				if (bCloseReaggro || (TimeInReturning >= Config.ReturnReaggroGrace && CanDetectPlayer(Player)))
				{
					StartChasing(Player);
					return;
				}
			}
		}
	}

	MoveToward(HomeLocation, DeltaTime, Dungeon.IsValid());
}

const AGrimVaultCharacter* UGrimVaultEnemyAIComponent::FindPlayerTarget() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	const AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!Hero || !Hero->IsAlive() || Hero->IsFlying())
	{
		return nullptr;
	}
	return Hero;
}

bool UGrimVaultEnemyAIComponent::HasCloseAwareness(const AGrimVaultCharacter* Target, float MaxRadius) const
{
	const AActor* Owner = GetOwner();
	if (!Owner || !Target || MaxRadius <= 0.0f)
	{
		return false;
	}

	const FVector OwnerLoc = Owner->GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();
	if (FVector::Dist2D(OwnerLoc, TargetLoc) > MaxRadius)
	{
		return false;
	}

	const FVector Start = OwnerLoc + FVector(0.0, 0.0, Config.EyeHeightOffset);
	const FVector End = TargetLoc + FVector(0.0, 0.0, 40.0);
	if (IsBlockedByClosedDoor(Start, End))
	{
		return false;
	}
	if (!Dungeon.IsValid())
	{
		return true;
	}

	TArray<FVector> TempPath;
	if (DungeonPathfinder::FindPath(*Dungeon.Get(), OwnerLoc, TargetLoc, true, TempPath) && TempPath.Num() > 0)
	{
		double PathLength = FVector::Dist2D(OwnerLoc, TempPath[0]);
		for (int32 Index = 1; Index < TempPath.Num(); ++Index)
		{
			PathLength += FVector::Dist2D(TempPath[Index - 1], TempPath[Index]);
		}
		return PathLength <= MaxRadius * 1.8f;
	}
	return false;
}

bool UGrimVaultEnemyAIComponent::CanDetectPlayer(const AGrimVaultCharacter* Player) const
{
	const AActor* Owner = GetOwner();
	if (!Owner || !Player || !Player->IsAlive() || Player->IsFlying())
	{
		return false;
	}

	const double Dist2D = FVector::Dist2D(Owner->GetActorLocation(), Player->GetActorLocation());
	if (Dist2D <= Config.AggroRadius && HasLineOfSight(Player))
	{
		return true;
	}

	return HasCloseAwareness(Player, Config.ProximityAggroRadius);
}

bool UGrimVaultEnemyAIComponent::IsBlockedByClosedDoor(const FVector& Start, const FVector& End) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FVector Dir = End - Start;
	for (TActorIterator<AGrimVaultDoor> It(World); It; ++It)
	{
		if (It->IsClosed() && FMath::LineBoxIntersection(It->GetDoorwayBox(), Start, End, Dir))
		{
			return true;
		}
	}
	return false;
}

bool UGrimVaultEnemyAIComponent::HasLineOfSight(const AActor* Target) const
{
	const AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !Target || !World)
	{
		return false;
	}

	const FVector Start = Owner->GetActorLocation() + FVector(0.0, 0.0, Config.EyeHeightOffset);
	const FVector End = Target->GetActorLocation() + FVector(0.0, 0.0, 40.0);

	FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemyLOS), false);
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}

	auto IsRayClear = [this, World, &Query](const FVector& A, const FVector& B)
	{
		if (IsBlockedByClosedDoor(A, B))
		{
			return false;
		}
		FHitResult Hit;
		return !World->LineTraceSingleByChannel(Hit, A, B, ECC_Visibility, Query);
	};

	if (IsRayClear(Start, End))
	{
		return true;
	}

	// Offset laterally so doorway jambs or wall corners do not break LOS when the target is visible past the edge.
	const FVector Dir2D = (End - Start).GetSafeNormal2D();
	if (!Dir2D.IsNearlyZero())
	{
		const FVector Side = FVector(-Dir2D.Y, Dir2D.X, 0.0) * 45.0;
		return IsRayClear(Start + Side, End + Side) || IsRayClear(Start - Side, End - Side);
	}
	return false;
}

void UGrimVaultEnemyAIComponent::StartChasing(const AGrimVaultCharacter* Target)
{
	if (!Target)
	{
		return;
	}

	const bool bWasAlert = (State == EGrimVaultEnemyState::Chasing || State == EGrimVaultEnemyState::Attacking);
	EnterState(EGrimVaultEnemyState::Chasing);
	CurrentTarget = Target;
	bHardLeash = false;
	bHasLOS = HasLineOfSight(Target);
	bTargetAware = true;
	LastKnownTargetLocation = Target->GetActorLocation();
	TimeSinceLastSeen = 0.0f;
	TimeAtLastKnown = 0.0f;
	RepathTimer = 0.0f;
	PerceptionTimer = Config.PerceptionInterval;
	LastGiveUpReason.Empty();
	UpdatePath(LastKnownTargetLocation);
	if (!bWasAlert)
	{
		if (AGrimVaultEnemy* Owner = Cast<AGrimVaultEnemy>(GetOwner()))
		{
			Owner->OnAggro(Target);
		}
	}
}

void UGrimVaultEnemyAIComponent::StartReturning(bool bInHardLeash, const TCHAR* Reason)
{
	EnterState(EGrimVaultEnemyState::Returning);
	CurrentTarget.Reset();
	bHardLeash = bInHardLeash;
	bHasLOS = false;
	bTargetAware = false;
	TimeInReturning = 0.0f;
	TimeAtLastKnown = 0.0f;
	RepathTimer = 0.0f;
	PerceptionTimer = Config.PerceptionInterval;
	LastGiveUpReason = Reason ? Reason : TEXT("");
	Path.Reset();
	PathIndex = 0;

	if (Config.bReturnToHome && Dungeon.IsValid())
	{
		UpdatePath(HomeLocation);
	}
}

void UGrimVaultEnemyAIComponent::UpdatePath(const FVector& Destination)
{
	const AActor* Owner = GetOwner();
	if (!Owner || !Dungeon.IsValid())
	{
		Path.Reset();
		PathIndex = 0;
		return;
	}

	TArray<FVector> NewPath;
	if (DungeonPathfinder::FindPath(*Dungeon.Get(), Owner->GetActorLocation(), Destination, true, NewPath))
	{
		Path = MoveTemp(NewPath);
		PathIndex = 0;
		LastPathGoal = Destination;
	}
}

void UGrimVaultEnemyAIComponent::MoveToward(const FVector& Destination, float DeltaTime, bool bUsePathfinder)
{
	AGrimVaultEnemy* Owner = CastChecked<AGrimVaultEnemy>(GetOwner());
	const FVector OwnerLoc = Owner->GetActorLocation();

	FVector Waypoint = Destination;
	if (bUsePathfinder)
	{
		RepathTimer -= DeltaTime;
		const bool bGoalMoved = FVector::Dist2D(Destination, LastPathGoal) > 150.0;
		if (RepathTimer <= 0.0f || bGoalMoved || !Path.IsValidIndex(PathIndex))
		{
			RepathTimer = Config.RepathInterval;
			UpdatePath(Destination);
		}

		while (Path.IsValidIndex(PathIndex) && FVector::Dist2D(OwnerLoc, Path[PathIndex]) < Config.ArriveDistance)
		{
			++PathIndex;
		}
		if (Path.IsValidIndex(PathIndex))
		{
			Waypoint = Path[PathIndex];
		}
	}

	FVector MoveDir = Waypoint - OwnerLoc;
	MoveDir.Z = 0.0;
	const double Dist = MoveDir.Size();
	if (Dist <= UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	MoveDir /= Dist;

	FVector Separation = FVector::ZeroVector;
	if (Config.SeparationRadius > 0.0f && Config.SeparationWeight > 0.0f)
	{
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AGrimVaultEnemy> It(World); It; ++It)
			{
				const AGrimVaultEnemy* Other = *It;
				if (!Other || Other == Owner || Other->IsDead())
				{
					continue;
				}
				FVector Away = OwnerLoc - Other->GetActorLocation();
				Away.Z = 0.0;
				const double OtherDist = Away.Size();
				if (OtherDist > 1.0 && OtherDist < Config.SeparationRadius)
				{
					Separation += (Away / OtherDist) * ((Config.SeparationRadius - OtherDist) / Config.SeparationRadius);
				}
			}
		}
	}

	const FVector Combined = (MoveDir + Separation * Config.SeparationWeight).GetSafeNormal2D();
	Owner->AddMovementInput(Combined.IsNearlyZero() ? MoveDir : Combined);
}

void UGrimVaultEnemyAIComponent::FaceLocation(const FVector& TargetLocation, float DeltaTime, float TurnRate) const
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	FVector ToTarget = TargetLocation - Owner->GetActorLocation();
	ToTarget.Z = 0.0;
	if (!ToTarget.IsNearlyZero())
	{
		const FRotator Current = Owner->GetActorRotation();
		const FRotator Desired = ToTarget.Rotation();
		Owner->SetActorRotation(FMath::RInterpConstantTo(Current, Desired, DeltaTime, TurnRate));
	}
}

void UGrimVaultEnemyAIComponent::DrawDebugInfo() const
{
	const UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return;
	}

	const FVector Loc = Owner->GetActorLocation();
	const FVector FloorLoc(Loc.X, Loc.Y, 10.0f);

	DrawDebugCircle(World, FloorLoc, Config.AggroRadius, 40, FColor::Green, false, -1.0f, 0, 2.0f, FVector(1, 0, 0), FVector(0, 1, 0), false);
	DrawDebugCircle(World, FloorLoc, Config.LoseAggroRadius, 48, FColor::Yellow, false, -1.0f, 0, 2.0f, FVector(1, 0, 0), FVector(0, 1, 0), false);
	DrawDebugCircle(World, FloorLoc, Config.AttackRange, 24, FColor::Red, false, -1.0f, 0, 2.0f, FVector(1, 0, 0), FVector(0, 1, 0), false);
	DrawDebugLine(World, Loc, HomeLocation, FColor::Blue, false, -1.0f, 0, 1.5f);

	const float DistHome = static_cast<float>(FVector::Dist2D(Loc, HomeLocation));
	const FString ReasonSuffix = LastGiveUpReason.IsEmpty() ? FString() : FString::Printf(TEXT(" [%s]"), *LastGiveUpReason);
	const FString Label = FString::Printf(TEXT("%s (LOS:%d Aware:%d Home:%.0f)%s"),
		StateName(State), bHasLOS ? 1 : 0, bTargetAware ? 1 : 0, DistHome, *ReasonSuffix);
	DrawDebugString(World, Loc + FVector(0.0, 0.0, 240.0), Label, nullptr, FColor::White, 0.0f, true);

	if (Path.IsValidIndex(PathIndex))
	{
		FVector Prev = FloorLoc;
		for (int32 Index = PathIndex; Index < Path.Num(); ++Index)
		{
			const FVector Pt(Path[Index].X, Path[Index].Y, 15.0f);
			DrawDebugLine(World, Prev, Pt, FColor::Cyan, false, -1.0f, 0, 3.0f);
			DrawDebugSphere(World, Pt, 18.0f, 8, FColor::Cyan, false, -1.0f, 0, 1.0f);
			Prev = Pt;
		}
	}
}
