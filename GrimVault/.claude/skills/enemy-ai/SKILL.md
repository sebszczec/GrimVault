---
name: enemy-ai
description: Build, extend, tune, and debug GrimVault's shared C++ enemy intelligence, animation, and spawning system (AGrimVaultEnemy, UGrimVaultEnemyAIComponent, UGrimVaultEnemyAnimInstance, AGrimVaultFireGolem, and monster_pack spawning). Use when adding a new enemy class, tuning aggro/chase/leash/attack parameters, fixing enemy pathing or closed-door line of sight, or debugging enemy animations and death behavior.
---

# GrimVault Enemy AI & Enemies

Shared enemy framework in pure C++ (no NavMesh, no AnimBP, no Behavior Tree).
Full Polish design doc: `GrimVault/Docs/enemy_ai.md`.

## Architecture (`GrimVault/Source/GrimVault/`)

| Class | Role |
|---|---|
| `AGrimVaultEnemy` | Abstract `ACharacter` base: HP, `ApplyDamage`, `Die`, `StartAttack` (dynamic montage on `DefaultSlot`), `OnDied` hook, owns `AIComponent`. |
| `UGrimVaultEnemyAIComponent` | Shared FSM (`Idle`, `Chasing`, `Attacking`, `Returning`, `Dead`), staggered perception, closed-door-aware LOS, `DungeonPathfinder` A* navigation, local enemy separation, and 3-condition leash. |
| `UGrimVaultEnemyAnimInstance` | Shared code-only anim proxy: `FGrimVaultLocomotionNode` (`Idle/Walk/Run`) -> `DefaultSlot` -> `FGrimVaultEnemyDeathNode` (smooth blend to `Dead`, holds final frame). |
| `AGrimVaultFireGolem` | Concrete enemy (`SK_FireGolem`, `MaxHealth = 100`, 400 uu tall, `AttackRange = 450 uu` / 4.5 m using `Zombie_Scream`, `DeathAnim = A_FireGolem_Dead`, fades `GlowLight` over 1.5 s in `OnDied`). |
| `AGrimVaultHUD::DrawEnemyHealthBars` | Draws floating enemy `Life` bar + `DisplayName` above damaged, hovered, or nearby engaged enemies. |
| `ADungeonLevelActor::GetMarkerLocations` | Returns world-space centres of level JSON markers (`monster_pack`); `AGrimVaultGameModeBase::SpawnEnemies` spawns 1 enemy per `monster_pack` in `InitGame` and `RebuildDungeon` (`R`). |

## FSM & Key Rules

- **Idle -> Chasing**:
  - Sight: `Dist2D <= AggroRadius` (1400 uu) AND `HasLineOfSight` (center + `±45 uu` side `ECC_Visibility` traces ignoring pawns + `AGrimVaultDoor::IsClosed()` doorway box intersection).
  - Proximity: `Dist2D <= ProximityAggroRadius` (350 uu) AND no closed door AND short `DungeonPathfinder` path (`<= 1.8 * ProximityAggroRadius`). While chasing, `CloseChaseRadius` (600 uu) maintains awareness around pillars/corners.
  - Damage: `ApplyDamage` provokes immediately unless dead, `Attacking` or `bHardLeash`. A hit must never leave `Attacking`: the enemy would move while the full-body attack montage plays.
  - Hero is ignored while dead (`!IsAlive()`) or flying (`IsFlying()`).
- **Chasing -> Attacking**: `bHasLOS && Dist2D <= AttackRange` (450 uu for FireGolem, base 280 uu) and `AttackCooldownRemaining <= 0`. Stops, faces target, plays `AttackAnim` montage; `OnAttackMontageBlendingOut` triggers `NotifyAttackFinished()`.
- **Chasing -> Returning (Leash)**:
  1. `Dist2D(Owner, Target) > LoseAggroRadius` (2200 uu)
  2. `Dist2D(Owner, HomeLocation) > MaxLeashDistance` (3600 uu) when player is disengaging (`DistToTarget > 0.6 * AggroRadius || !bHasLOS`), or `> HardLeashDistance` (5200 uu) unconditionally — sets `bHardLeash = true` until within 45% of `MaxLeashDistance`
  3. Lost awareness (`!bTargetAware`) for `>= LoseSightDuration` (4.0 s) or waited `1.0 s` at `LastKnownTargetLocation` after refreshing LOS without finding hero
- **Returning -> Idle**: walks back at `WalkSpeed` via `DungeonPathfinder` to `HomeLocation`, rotates to `HomeRotation`, enters `Idle`. Can re-aggro immediately at close range with LOS, or after `ReturnReaggroGrace` (0.75 s), if not `bHardLeash`.

## Critical Invariants (Do Not Break)

1. **Death collision order**: in `AGrimVaultEnemy::Die()`, ALWAYS call `Movement->StopMovementImmediately(); Movement->DisableMovement();` BEFORE `GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision)`. Otherwise the corpse falls through the floor.
2. **Animation clip speed scaling**: `FGrimVaultEnemyAnimProxy::PreUpdate` divides `GetVelocity().Size2D()` by `Body->GetComponentScale().Z`. Always set `AnimWalkSpeed = WalkSpeed / BodyScale` and `AnimRunSpeed = ChaseSpeed / BodyScale` in every enemy subclass constructor.
3. **Closed doors have `NoCollision` on leaves**: `HasLineOfSight` MUST keep checking `AGrimVaultDoor::IsClosed()` + `FMath::LineBoxIntersection(Door->GetDoorwayBox(), ...)` so enemies cannot see through closed doors.
4. **`InitializeAtSpawn` vs `BeginPlay` order**: `AGrimVaultGameModeBase::SpawnEnemies()` calls `InitializeAtSpawn()` during `InitGame()` before `BeginPlay()`. `AIComponent::BeginPlay()` must check `if (!bInitialized)` before defaulting `HomeLocation`/`Dungeon`.

## Adding a New Enemy

1. Subclass `AGrimVaultEnemy`.
2. In constructor: configure capsule, `GetMesh()` scale/offset/yaw, assign `IdleAnim`, `WalkAnim`, `RunAnim`, `AttackAnim`, `DeathAnim`, set `WalkSpeed`, `ChaseSpeed`, `AnimWalkSpeed = WalkSpeed / BodyScale`, `AnimRunSpeed = ChaseSpeed / BodyScale`, and tune `AIComponent->Config`.
3. Override `OnDied()` (and `Tick` if fading lights/VFX) if the enemy has extra components to shut down on death.
4. Compile with the `build-game` skill and test with `ToggleEnemyAIDebug`.

## Debug Console Commands (`AGrimVaultPlayerController`)

- `ToggleEnemyAIDebug` — draws state + LOS label, `AggroRadius` (green), `LoseAggroRadius` (yellow), `AttackRange` (red), home tether (blue), and A* path (cyan).
- `DamageNearestEnemy <Amount>` — tests provoke-on-damage and HP loss.
- `KillNearestEnemy` / `KillAllEnemies` — tests `Dead` animation, collision disable, and `OnDied` fade.
