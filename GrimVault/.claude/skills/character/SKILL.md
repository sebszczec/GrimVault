---
name: character
description: Build and change GrimVault's hero (the undead knight) and its weapons - Meshy model and rig, Blender fist/clip/sword prep, Unreal import (SK_Warlord, clips, weapon_r socket, swords, DA_Sword data assets) and the C++ that animates and arms it. Use when adding or replacing a weapon, adding or swapping an animation clip, re-rigging or replacing the hero, or when the hero looks wrong in game (sword floating or rotated, T-pose, sliding, missing texture).
---

# Hero and weapons

## Pipeline

| Step | Tool | Output |
|---|---|---|
| Concept (front/back A-pose, empty hands; each sword lying flat) | Nano Banana | `Dungeon/Art/Knight/banana_output/` |
| Model, rig, clips | Meshy skill: image-to-3d smart topology → rigging → animate (library ids) | `Dungeon/Art/Knight/meshy_output/knight/*.glb` |
| Fists, clips merged, hips in place, 30 fps | Blender `~/.claude/skills/blender/scripts/meshy_rig_fist_export.py` | `Dungeon/Art/Knight/SK/SK_Knight.fbx` + `T_Knight_*.png` |
| Swords: pivot on grip, blade +Z, guard X | Blender `prep_weapon.py` | `Dungeon/Art/Weapons/Swords/SM_Sword_NN.fbx` + `T_Sword_NN_*.png` |
| Unreal assets | `scripts/ue_build_character.py` (commandlet, editor closed, module built) | `/Game/Characters/...` |

Blender knight build (current clips; Meshy library ids: 89 Combat Idle, 4 Attack, 97 Left Slash, 102 Sword Judgment):
```
blender -b --factory-startup --python-exit-code 1 --python meshy_rig_fist_export.py -- \
  <meshy>/SK_Knight.glb Dungeon/Art/Knight/SK <preview dir> --radius 10 --in-place \
  --anims "<meshy>/A_Knight_Combat.glb,Run=<meshy>/A_Knight_Run.glb,Walk=<meshy>/A_Knight_Walk.glb,Attack_Judgment=<meshy>/A_Knight_SwordJudgment.glb" \
  --drop Thrust_Slash --rename "Combat_Stance=Idle,Attack=Attack_Overhead,Left_Slash=Attack_Slash"
```
- The Meshy rig has **no finger bones**: the script curls the fingers in the rest-pose mesh (`--angle` 200, `--knuckle` 0.5),
  so the fist holds in every clip. `--sword SM_...fbx` renders check frames with the sword in the grip.
- `--in-place` removes the hips' sideways offset and forward drift (Combat Idle stood 41 cm aside, Sword Judgment lunged 1.2 m).
  There is no root bone (the root is `Hips`), so no root motion.
- Scene at 30 fps (Meshy's rate). Unreal refuses clips whose length is not a whole number of frames.
- Its JSON prints `grip_center_world`, `grip_axis_world`, `hand_dir_world` for the right hand: pass them to
  `ue_build_character.py --grip/--grip-axis/--hand-dir` if the knight is rebuilt (the defaults are the current knight's).

## Unreal import

```
UnrealEditor-Cmd.exe GrimVault.uproject -run=pythonscript "-script=<abs>/.claude/skills/character/scripts/ue_build_character.py" \
  -unattended -nosplash -nop4 -stdout -FullStdOutLogOutput 2>&1 | grep -E "CHARACTER_BUILD|LogPython: Error|LogInterchangeEngine: Error"
```
- The FBX goes through Interchange. Clips are named `SK_KnightArmature_<Clip>` next to the mesh, and the C++ uses those paths.
  A reimport updates the mesh but **not the clips**: to replace clips, delete `Content/Characters/Knight/SK_KnightArmature_*.uasset`
  with the editor closed, then run the script. (The commandlet cannot delete or rename them, because the C++ class defaults hold them.)
- The socket `weapon_r` on `RightHand` is computed from the Blender grip: Blender world → UE mesh space is (x, −y, z) × 100,
  and the mesh faces +Y (`headfront` bone), so the character turns it −90° yaw.
- Material `M_Character`: glTF metallic-roughness (G = rough, B = metal), `Color` tint, saturated **green** texels glow by
  `EmissiveStrength` (`--glow 3=4.0`: the cursed sword's runes).
- In Python, struct array elements are copies: build a new list and assign it (the material slots were lost that way once).

### Extra Meshy clips (Warlord)

Clips downloaded from Meshy (`..._animated_ue5_mannequin_without_skin_<Clip>.fbx` in `Dungeon/Art/Player/<Meshy folder>/`) go onto the
existing skeleton with `scripts/ue_import_warlord_clips.py` (editor closed; run it like the build script, with the arguments
`<FbxSuffix>=<AssetName>` inside the `-script=` string, e.g. `Cautious_Crouch_Walk_Left=A_Warlord_Strafe_Left`; Forward/Backward come from `Cautious_Crouch_Walk_Forward_inplace` / `..._Backward_inplace`). Assets land in
`Content/Characters/Warlord/` as `A_Warlord_<Name>`; load them in `UGrimVaultHeroAnimInstance`'s constructor with `FObjectFinder`.
Clips that are not "inplace" drift a little; `FGrimVaultPelvisLockNode` already centres the pelvis in XY, so that is harmless.

## Code

| File | What it owns |
|---|---|
| `GrimVaultWeaponData` | `UPrimaryDataAsset`: `Mesh`, `AttackAnims` (index 0 plays), `AttackPlayRate`, `Damage` (bonus added to `AGrimVaultCharacter::BaseDamage`), `MoveSpeedBonusPercent` (additive speed bonus applied under source `"Weapon"` when equipped), `AttackEffects` (Niagara systems played during a swing), `AttackLightIntensity` (cd, 0 = none), `AttackLightColor` and `AttackLightFlicker` (0 = steady icy shimmer, 1 = electric jitter). `DA_Sword_01` has lightning, `DA_Sword_02` has frost, `DA_Sword_03` has fire; see the tile-texture skill, "Sword lightning" / "Sword frost" / "Sword fire" |
| `GrimVaultHeroAnimInstance` | Anim graph in C++, with no AnimBP: `FGrimVaultHeroAnimProxy::GetCustomRootNode` → `FAnimNode_Slot` (DefaultSlot) → `FGrimVaultLocomotionNode` (idle/walk/run by ground speed, walk/run share one phase, play rate follows speed with soft compression up to `MaxLocomotionPlayRate` 2.5×; `WalkSpeed` 135 / `RunSpeed` 405 uu/s are the clips' own speeds). The hero faces the mouse, not its walking direction, so the proxy passes the velocity relative to the facing: moving away from it (dot < -0.15, hysteresis ±0.15) plays the walk/run phase in reverse (`bBackward`), and the sideways share (`Side`, -1 left … 1 right) smoothly crossfades `A_Warlord_Strafe_Left/Right` (Meshy "Cautious Crouch Walk", independent phases and weights so L↔R reversals don't pop, natural clip speeds `StrafeLeftSpeed` 120 / `StrafeRightSpeed` 100 uu/s, soft-compressed up to `MaxStrafePlayRate` 2.65×) by `SmoothStep(0.40, 0.85, abs(Side))`. With the gamepad right stick held (`AGrimVaultCharacter::IsGamepadAiming()`, `Locomotion.bDirectional`) walk/run is replaced by a four-way blend of `A_Warlord_Strafe_Forward/Backward/Left/Right` (weights = normalized forward/back/left/right shares of the velocity relative to the facing, `DirectionalAlpha` fades from walk/run, natural speeds `StrafeForwardSpeed`/`StrafeBackwardSpeed` 110 uu/s are estimates). Otherwise there is no dedicated backward clip |
| `GrimVaultCharacter` | `SK_Warlord` on `GetMesh()` at `BodyScale` 2.15 (capsule 84 × 192), `Weapon` static mesh in `weapon_r`, `Weapons` = `DA_Sword_01..03` (`DA_Sword_01` equipped by default; keys 1/2/3 disabled, `EquipWeapon(int32)` kept in C++). Base speeds `BaseWalkSpeed` 600 / `BaseRunSpeed` 1000 uu/s with `StrafeMoveSpeedMultiplier` (0.78× when strafing sideways) and named equipment modifier system (`MoveSpeedModifiers`, `SetMoveSpeedModifier` / `SetMoveSpeedPercentBonus` / `RemoveMoveSpeedModifier`). `Attack(Target)` turns, stops, plays `AttackAnims[EnabledAttack]` with `PlaySlotAnimationAsDynamicMontage`, and at `AttackHitFraction` (0.35) deals `BaseDamage + CurrentWeapon->Damage` (15 + 10 = 25) to enemies within `AttackReach` (340 uu) and `AttackArcHalfAngle` (70°) unless blocked by walls or closed doors; movement is ignored until the montage starts blending out. See `GrimVault/Docs/player_mechanics.md` |
| `GrimVaultPlayerController` | Visible cursor (`FInputModeGameAndUI`); the hero turns to the cursor on the ground plane in `AGrimVaultCharacter::Tick` (`GetCursorGroundPoint()`, `bOrientRotationToMovement` is off; not while dodging/attacking). Left mouse button → `Attack(FindAttackTarget())` towards the cursor with soft auto-aim, every frame while held (`ETriggerEvent::Triggered`). A call in the second half of a swing (`AttackBufferStart` 0.5) queues one more swing (latest target wins), started from `OnMontageBlendingOut`. Right mouse button → `Dodge` in the WASD input direction (or facing direction) |

To add a weapon: Banana image → Meshy image-to-3d (`meshy-t2`, ~4k tris) → `prep_weapon.py --length-m` → raise
`--swords` and add `DA_Sword_NN` to `WeaponAssets` in `GrimVaultCharacter.cpp` (and a key).
