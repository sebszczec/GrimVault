# Mechaniki Gracza (Hero) w GrimVault

Dokumentacja mechanik bohatera w GrimVault (`AGrimVaultCharacter`, `AGrimVaultPlayerController`, `UGrimVaultHeroAnimInstance`, `UGrimVaultWeaponData`, `AGrimVaultHUD`).

Zobacz też: [Mechaniki Wrogów i FireGolema (Life, Walka, Śmierć, AI)](./enemy_ai.md).

---

## 1. Postać, kamera i skala

| Element | Wartość / Implementacja |
|---|---|
| Klasa bohatera | `AGrimVaultCharacter` ([GrimVaultCharacter.h](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultCharacter.h), [.cpp](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultCharacter.cpp)) |
| Mesh | `/Game/Characters/Warlord/SK_Warlord` (`BodyScale = 2.15f`, obrót `-90°` yaw, kapsuła `84 × 192 uu`) |
| Kamera | Stały rzut izometryczny (`Pitch = -55°`, `Yaw = 45°`), brak obrotu za postacią, płynne śledzenie (`CameraLagSpeed = 10.0f`) |
| Zoom | Kółko myszy zmienia `ArmLength` w zakresie `800–3000 uu` (krok `150 uu`); klawisz `M` przełącza widok mapy (`Overview`, `Pitch = -85°`, `14000 uu`) |
| Rim Light | Chłodne tylne światło na kanale oświetlenia `1` (`800 cd`), podświetla sylwetkę pancerza względem ciemnej podłogi |

---

## 2. Poruszanie się i sterowanie

Sterowanie w stylu Diablo/ARPG (wszystkie akcje Enhanced Input tworzone w C++):

| Akcja | Wejście | Zachowanie |
|---|---|---|
| Obrót do kursora | **Mysz (ruch)** | Bohater patrzy na kursor: `AGrimVaultCharacter::GetCursorGroundPoint()` rzutuje promień z kursora na poziomą płaszczyznę na wysokości postaci (nie na geometrię lochu), a `Tick` obraca postać do tego punktu z prędkością `RotationRate = 1140°/s` (`bOrientRotationToMovement = false`). Martwa strefa `50 uu` wokół postaci; brak obrotu podczas uniku, ataku i latania. Kursor jest widoczny (`FInputModeGameAndUI`, zablokowany w oknie). Nie ma ruchu przez klik. |
| Ruch klawiaturą | **W / A / S / D** | Ruch względem obrotu kamery izometrycznej (`W` = w górę ekranu), niezależny od kierunku patrzenia (strafe i cofanie bez obrotu; ruch bokiem ma mnożnik `StrafeMoveSpeedMultiplier = 0.78f`). Zablokowany podczas ataku i uniku. |
| Bieg / Chód | **Left Shift** | Przełącza prędkość między `BaseWalkSpeed = 600 uu/s` a `BaseRunSpeed = 1000 uu/s`, skalowanymi przez modyfikatory ze sprzętu (`MoveSpeedModifiers`, `BaseMaxAcceleration = 4200`, `BaseBrakingDeceleration = 5600`, zwrot `1140°/s`). |
| Atak mieczem (Skill 1) | **LPM (klik / przytrzymanie)** lub **LPM na slocie 1 GUI** | Zatrzymuje ruch i wykonuje cięcie w stronę kursora: `FindAttackTarget()` wybiera najbliższego żywego wroga w stożku `AutoAimHalfAngle` wokół kierunku do kursora (do `AutoAimRange`), a bez wroga celuje w punkt kursora. Przytrzymanie LPM lub ponowne kliknięcie od połowy zamachu (`AttackBufferStart = 0.5`) kolejkuje kolejny cios. |
| Unik (Roll Dodge) | **PPM (klik)** | Wykonuje fizyczny przewrót w kierunku `W/A/S/D` (bez klawisza: w stronę kursora) (`A_Warlord_Roll_Dodge_3`). Obsługiwany bezpośrednio w `InputKey` (`IE_Pressed` i `IE_DoubleClick`, działa także przy kursorze nad HUD). Natychmiast przerywa aktywny atak (*dodge-cancel*); klik PPM od `DodgeBufferStart = 0.05` kolejkuje 2. szybki unik bezpośrednio po pierwszym (`MaxChainedDodges = 2`). |
| Zmiana broni | *(wyłączona pod 1/2/3)* | Bohater startuje z mieczem `DA_Sword_01`. Skróty klawiszowe `1/2/3` zmiany mieczy zostały wyłączone; metoda `EquipWeapon(int32)` pozostaje w C++ na potrzeby przyszłego systemu ekwipunku. |
| Skok | **Spacja** | Standardowy skok (`JumpZVelocity = 600 uu/s`). |
| Tryb latania | **F** | Przełącza kolizję i `MOVE_Flying` (`Q/E` góra/dół, `1500` / `4000 uu/s`). Przerywa aktywny unik; wrogowie ignorują gracza w trybie latania. |
| Przebudowa lochu | **R** | Czyści wrogów, przebudowuje poziom z `.level.json`, ustawia gracza na starcie i spawnuje nowe jednostki. |

### Gamepad (układ Xbox)

Ostatnio użyte urządzenie decyduje o celowaniu: ruch/przycisk gamepada ukrywa kursor i włącza celowanie stickiem, ruch lub klik myszy przywraca kursor (`AGrimVaultPlayerController::IsUsingGamepad()`, `AGrimVaultCharacter::GetAimPoint()`).

| Akcja | Gamepad |
|---|---|
| Ruch (względem kamery) | **Lewy drążek** |
| Celowanie / obrót | **Prawy drążek** (bez niego bohater patrzy w stronę ruchu) |
| Atak (przytrzymanie = kolejne cięcia) | **RT** lub **X** |
| Unik | **RB** lub **B** |
| Bieg (przytrzymaj) | **LB** |
| Skok | **A** |
| Tryb latania / góra-dół | **Y** / **D-pad ←→** |
| Zoom kamery | **D-pad ↑↓** |
| Widok mapy | **Select (Back)** |

Animacja ruchu przy celowaniu prawą gałką (`AGrimVaultCharacter::IsGamepadAiming()`): gdy pad jest aktywny i prawa gałka jest wychylona, `FGrimVaultLocomotionNode` zamiast chodu/biegu miesza cztery klipy `A_Warlord_Strafe_Forward/Backward/Left/Right` (Meshy „Cautious Crouch Walk”) według kierunku ruchu względem patrzenia (wagi znormalizowane, płynne przejście `DirectionalAlpha`). Naturalne prędkości klipów: `StrafeForwardSpeed` / `StrafeBackwardSpeed` = `110 uu/s`. Przy myszce lub puszczonej prawej gałce zostaje zwykły chód/bieg (tył jako odtwarzanie wstecz).

---

## 3. Statystyki i walka (Damage)

### Zasoby bohatera, obrażenia przyjmowane i śmierć
- **Health (Life):** `MaxHealth = 100.0f`, `Health = 100.0f` (`GetHealth()`, `GetMaxHealth()`, `GetHealthPercent()`, `SetHealth()`, `ModifyHealth()`, `ApplyDamage()`, `Die()`, `Revive()`, `IsAlive()`).
- **Otrzymywanie obrażeń (`ApplyDamage`):** redukuje `Health`, zapisuje `LastDamagedTime` (kula życia w HUD pokazuje płynny ubytek `HealthTrail`, bez migania krawędzi ekranu). Obrażenia są ignorowane, gdy bohater nie żyje, lata (`F`), lub znajduje się w oknie nietykalności uniku (`IsDodgeInvulnerable()`).
- **Śmierć i restart (`Die` / `Revive`):** po spadku `Health` do `0` przerywa bieżący atak/unik, zatrzymuje ruch i płynnie przechodzi do klipu `A_Warlord_Dying_Backwards` (węzeł `FGrimVaultDeathNode` na końcu grafu animacji). HUD wyświetla ekran `YOU DIED — Press R to restart`. Klawisz `R` (`RebuildDungeon`) wywołuje `Revive()`, przywracając pełne HP/Manę i czyszcząc kałuże lawy.
- **Mana:** `MaxMana = 100.0f`, `Mana = 100.0f` (`GetMana()`, `GetMaxMana()`, `GetManaPercent()`, `SetMana()`, `ModifyMana()`).
- **Prędkość ruchu i bonusy ze sprzętu (`MoveSpeedModifiers`):**
  $$\text{EffectiveSpeed} = (\text{BaseSpeed} + \sum \text{FlatBonus}) \times (1 + \sum \text{PercentBonus})$$
  - Wynik ograniczony do `[MinMoveSpeedMultiplier = 0.25, MaxMoveSpeedMultiplier = 2.5]` względem `BaseWalkSpeed = 600 uu/s` i `BaseRunSpeed = 1000 uu/s`, a przyspieszenie i hamowanie skalują się proporcjonalnie dla bonusów > 1×.
  - Nazwane sloty w `AGrimVaultCharacter`: `SetMoveSpeedModifier(SourceId, FGrimVaultMovementSpeedModifier)`, `SetMoveSpeedPercentBonus(SourceId, PercentBonus)`, `RemoveMoveSpeedModifier(SourceId)`, `ClearMoveSpeedModifiers()` (oraz odczyty `GetEffectiveWalkSpeed()`, `GetEffectiveRunSpeed()`, `GetMoveSpeedMultiplier()`).
  - `EquipWeapon()` automatycznie nakłada/usuwa slot `"Weapon"` z `UGrimVaultWeaponData::MoveSpeedBonusPercent`.

### Obrażenia (`Damage`) i detekcja trafień mieczem
- **Łączne obrażenia ciosu (`GetDamage()`):**
  $$\text{Damage} = \text{BaseDamage} + \text{CurrentWeapon->Damage}$$
  - Domyślnie `BaseDamage = 15.0f` oraz `UGrimVaultWeaponData::Damage = 10.0f` → **`25.0f` obrażeń na zamach** (4 ciosy zabijają FireGolema o `Life = 100`).
- **Parametry trafienia wręcz (`AGrimVaultCharacter`):**
  - `AttackReach = 340.0f` uu (zasięg środek–środek; uwzględnia też większe kapsuły wrogów ponad bazowe `84 uu`),
  - `AttackArcHalfAngle = 70.0f°` (stożek cięcia `140°` przed bohaterem; w bezpośrednim zwarciu `<= 190 uu` trafia niezależnie od kąta),
  - `AttackHitFraction = 0.35f` (moment zadania obrażeń w `35%` długości montażu ataku; dodatkowo zabezpieczenie przy zakończeniu montażu bez przerwania),
  - **Sprawdzenie przeszkód:** cięcie nie przechodzi przez ściany (`ECC_Visibility`) ani zamknięte drzwi (`AGrimVaultDoor::IsClosed()`).
- **Reakcja wroga:** trafienie wywołuje `Enemy->ApplyDamage(Damage, this)` (prowokuje AI do pościgu lub uruchamia śmierć przy `Life <= 0`).

### Bronie (`UGrimVaultWeaponData`)
- Trzymane w gnieździe `weapon_r` (`UStaticMeshComponent *Weapon`), domyślnie wyposażony jest `DA_Sword_01`.
- `DA_Sword_01` (błyskawice), `DA_Sword_02` (mróz), `DA_Sword_03` (ogień) odpalają przypisane systemy Niagara (`AttackEffects`) oraz dynamiczne światło ostrza (`WeaponLight`) podczas trwania zamachu.

### Unik (`Roll Dodge`)
- **Wyzwolenie (`AGrimVaultCharacter::Dodge` / `AGrimVaultPlayerController::InputKey`):** pod **PPM** (`IE_Pressed` oraz `IE_DoubleClick`, niezależnie od tego, czy kursor znajduje się nad HUD czy przytrzymywany jest LPM); kierunek to kierunek wciśniętych `W/A/S/D` (`GetMoveInputDirection()`), a bez nich kierunek patrzenia, czyli w stronę kursora.
- **Animacja i synchronizacja z kapsułą:** odtwarza montaż `A_Warlord_Roll_Dodge_3` (`DodgePlayRate = 1.85f`, ok. `0.88 s`) z korektą obrotu `DodgeAnimYawOffset = 45.0°`, płynnie wygaszaną przed końcem montażu (`SmoothStep(0.55, 0.82)`). Kość `pelvis` jest wyśrodkowana w płaszczyźnie `XY` przez `FGrimVaultPelvisLockNode`, co eliminuje zarówno dryf w `A_Warlord_Roll_Dodge_3`, jak i przeskok przy przejściu do `Combat_Stance`. Przemieszczenie na dystansie `DodgeDistance = 260.0 uu` (~`1.3` kafelka) realizowane jest deterministycznie metodą `SafeMoveUpdatedComponent` w oknie ruchu `0.08–0.72` (podczas fazy wstawania stopy stoją już stabilnie na ziemi) — postać zostaje dokładnie w miejscu zakończenia przewrotu, a przy zderzeniu na wprost ze ścianą lub centralnie z wrogiem turla się w miejscu (bez ślizgania się na boki i bez przenikania).
- **Dodge-cancel, buforowanie i cooldown:** uruchomienie uniku natychmiast przerywa bieżący atak mieczem (`AttackMontage`) i gasi efekty ostrza. Kliknięcie **PPM** podczas trwania 1. uniku (od `DodgeBufferStart = 0.05` postępu montażu) buforuje 1 kolejny unik (`MaxChainedDodges = 2`), który odpala się natychmiast po zakończeniu pierwszego bez przerwy na cooldown; ponadto kliknięcie na `0.25 s` przed końcem cooldownu (`DodgeCooldownBufferWindow`) buforuje unik do natychmiastowego odpalenia po odnowieniu (kliknięcie LPM anuluje bufor). Po zakończeniu pojedynczego uniku lub pary uników obowiązuje `DodgeCooldown = 0.35 s` (`GetDodgeCooldownRemaining()`).
- **Okno nietykalności:** `IsDodgeInvulnerable()` zwraca `true` w przedziale znormalizowanego postępu montażu `DodgeIFrameStart = 0.10` – `DodgeIFrameEnd = 0.75`.

---

## 4. Animacje bohatera (`UGrimVaultHeroAnimInstance`)

- Graf animacji budowany w czystym C++ (`FGrimVaultHeroAnimProxy`), bez Animation Blueprint:
  - `FGrimVaultLocomotionNode`: płynne mieszanie `Idle ↔ Walk ↔ Run` (`A_Warlord_Walking` przy `WalkSpeed = 135 uu/s` w skali klipu, `A_Warlord_Running` przy `RunSpeed = 405 uu/s`) na podstawie `Velocity.Size2D() / BodyScale` (z martwą strefą `< 5 uu/s`), z tempem klipu dopasowanym do długości kroku (`ComputePlayRate`: liniowo do `1.75×`, miękka kompresja do `MaxLocomotionPlayRate = 2.5×`). Ruch tyłem do facingu odtwarza ten cykl wstecz (histereza ±0.15 wokół 90°), a ruch bokiem płynnie crossfaduje osobne klipy `A_Warlord_Strafe_Left` (`StrafeLeftSpeed = 120`) i `A_Warlord_Strafe_Right` (`StrafeRightSpeed = 100`) z niezależnymi wagami i fazami (`SmoothStep(0.40, 0.85)`, miękka kompresja do `MaxStrafePlayRate = 2.65×`).
  - `FAnimNode_Slot` (`DefaultSlot`): nakłada dynamiczne montaże ataku (`AttackPlayRate` z `UGrimVaultWeaponData`) oraz uniku (`A_Warlord_Roll_Dodge_3`).
  - `FGrimVaultPelvisLockNode`: w przestrzeni komponentu utrzymuje translację `X/Y` kości `pelvis` w centrum kapsuły `(0, 0)` dla `Combat_Stance`, `Walking`, `Running` oraz `Roll_Dodge_3` (natychmiastowa blokada przy uniku), natomiast podczas ataku (`Left_Slash`) oraz śmierci płynnie zwalnia blokadę (`bAllowSway`), zachowując naturalne przenoszenie ciężaru ciała bez ślizgania się stóp.
  - `FGrimVaultDeathNode` (węzeł wyjściowy): gdy `bDead == true`, płynnie miesza (`0.15 s`) pozę do `A_Warlord_Dying_Backwards` i zatrzymuje ją na ostatniej klatce aż do `Revive()`.

---

## 5. Interfejs HUD (`AGrimVaultHUD`)

- **Dolny pasek akcji:** gotycka kula życia (**Health**) po lewej i kula many (**Mana**) po prawej z płynnym wskaźnikiem straty (`HealthTrail` / `ManaTrail`), tooltipem po najechaniu oraz 5 slotami umiejętności w centrum:
  - **Slot 1 (`Sword Attack`):** wyświetla ikonę `T_UI_Skill_SwordAttack` w gotyckiej ramce z pazurami i oznaczeniem `"1"`, podświetla obramowanie podczas aktywnego ataku, pozwala wyzwolić cięcie kliknięciem LPM (`GetSkillSlotAtPoint`) oraz pokazuje tooltip z aktualnymi obrażeniami (`Dmg`) po najechaniu kursorem.
- **Paski życia wrogów:** wyświetlają się nad głowami wrogów rannych, wskazanych kursorem lub aktywnie walczących w pobliżu (`1200 uu`).
- **Minimapa (prawy górny róg):** mgła wojny z promieniem odkrywania `RevealRadius = 6` kafelków, obraca się zgodnie z kamerą, oznacza pochodnie oraz schody góra/dół; resetuje się przy `R`.
- **Licznik FPS (lewy górny róg):** odświeżany 4×/s.

---

## 6. Komendy konsoli debugowej (`AGrimVaultPlayerController`)

- `HeroSetHealth <Value>` — ustawia `Health` bohatera (test kuli życia w HUD).
- `HeroSetMana <Value>` — ustawia `Mana` bohatera (test kuli many w HUD).
- `HeroSetDamage <Value>` — ustawia bazowe `BaseDamage` bohatera (np. `HeroSetDamage 90` pozwala zabić golema jednym ciosem).
- `HeroSetMoveSpeedBonus <Percent>` — ustawia tymczasowy bonus prędkości ruchu (np. `HeroSetMoveSpeedBonus 0.4` daje +40%, `0` usuwa bonus).
