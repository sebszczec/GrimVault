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
| Ruch kursorem | **LPM (klik / przytrzymanie)** | Wyznacza ścieżkę A* po siatce lochu (`DungeonPathfinder::FindPath`, odświeżanie co `0.15 s` przy trzymaniu) i prowadzi bohatera. Anuluje buforowany atak (poza kliknięciem w aktywny slot umiejętności na HUD). |
| Ruch klawiaturą | **W / A / S / D** | Ruch względem obrotu kamery izometrycznej (`W` = w górę ekranu). Anuluje bieżącą ścieżkę z LPM (zablokowane podczas ataku i uniku). |
| Bieg / Chód | **Left Shift** | Przełącza prędkość między `WalkSpeed = 600 uu/s` a `RunSpeed = 1000 uu/s` (szybkie hamowanie `BrakingDecelerationWalking = 5600`, `MaxAcceleration = 4200`, zwrot `1140°/s`). |
| Atak mieczem (Skill 1) | **1 / NumPad 1** lub **LPM na slocie 1 GUI** | Zatrzymuje ruch, obraca bohatera do punktu pod kursorem (lub przed siebie przy kliknięciu slotu GUI) i wykonuje cięcie mieczem. Przytrzymanie `1` lub ponowne naciśnięcie od połowy zamachu (`AttackBufferStart = 0.5`) kolejkuje kolejny cios. |
| Unik (Roll Dodge) | **PPM (klik)** | Wykonuje fizyczny przewrót w kierunku kursora (`A_Warlord_Roll_Dodge_3`). Obsługiwany bezpośrednio w `InputKey` (`IE_Pressed` i `IE_DoubleClick`, działa także przy kursorze nad HUD). Natychmiast przerywa aktywny atak (*dodge-cancel*) i ścieżkę LPM; klik PPM od `DodgeBufferStart = 0.05` kolejkuje 2. szybki unik bezpośrednio po pierwszym (`MaxChainedDodges = 2`). |
| Zmiana broni | *(wyłączona pod 1/2/3)* | Bohater startuje z mieczem `DA_Sword_01`. Skróty klawiszowe `1/2/3` zmiany mieczy zostały wyłączone; metoda `EquipWeapon(int32)` pozostaje w C++ na potrzeby przyszłego systemu ekwipunku. |
| Skok | **Spacja** | Standardowy skok (`JumpZVelocity = 600 uu/s`). |
| Tryb latania | **F** | Przełącza kolizję i `MOVE_Flying` (`Q/E` góra/dół, `1500` / `4000 uu/s`). Przerywa aktywny unik; wrogowie ignorują gracza w trybie latania. |
| Przebudowa lochu | **R** | Czyści wrogów, przebudowuje poziom z `.level.json`, ustawia gracza na starcie i spawnuje nowe jednostki. |

---

## 3. Statystyki i walka (Damage)

### Zasoby bohatera
- **Health (Life):** `MaxHealth = 100.0f`, `Health = 100.0f` (`GetHealth()`, `GetMaxHealth()`, `GetHealthPercent()`, `SetHealth()`, `ModifyHealth()`, `IsAlive()`).
- **Mana:** `MaxMana = 100.0f`, `Mana = 100.0f` (`GetMana()`, `GetMaxMana()`, `GetManaPercent()`, `SetMana()`, `ModifyMana()`).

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
- **Wyzwolenie (`AGrimVaultCharacter::Dodge` / `AGrimVaultPlayerController::InputKey`):** pod **PPM** (`IE_Pressed` oraz `IE_DoubleClick`, niezależnie od tego, czy kursor znajduje się nad HUD czy przytrzymywany jest LPM); kierunek wyliczany jest 2D do punktu pod kursorem.
- **Animacja i synchronizacja z kapsułą:** odtwarza montaż `A_Warlord_Roll_Dodge_3` (`DodgePlayRate = 1.85f`, ok. `0.88 s`) z korektą obrotu `DodgeAnimYawOffset = 45.0°`, płynnie wygaszaną przed końcem montażu (`SmoothStep(0.55, 0.82)`). Kość `pelvis` jest wyśrodkowana w płaszczyźnie `XY` przez `FGrimVaultPelvisLockNode`, co eliminuje zarówno dryf w `A_Warlord_Roll_Dodge_3`, jak i przeskok przy przejściu do `Combat_Stance`. Przemieszczenie na dystansie `DodgeDistance = 260.0 uu` (~`1.3` kafelka) realizowane jest deterministycznie metodą `SafeMoveUpdatedComponent` w oknie ruchu `0.08–0.72` (podczas fazy wstawania stopy stoją już stabilnie na ziemi) — postać zostaje dokładnie w miejscu zakończenia przewrotu, a przy zderzeniu na wprost ze ścianą lub centralnie z wrogiem turla się w miejscu (bez ślizgania się na boki i bez przenikania).
- **Dodge-cancel, buforowanie i cooldown:** uruchomienie uniku natychmiast przerywa bieżący atak mieczem (`AttackMontage`) i gasi efekty ostrza. Kliknięcie **PPM** podczas trwania 1. uniku (od `DodgeBufferStart = 0.05` postępu montażu) buforuje 1 kolejny unik (`MaxChainedDodges = 2`), który odpala się natychmiast po zakończeniu pierwszego bez przerwy na cooldown; ponadto kliknięcie na `0.25 s` przed końcem cooldownu (`DodgeCooldownBufferWindow`) buforuje unik do natychmiastowego odpalenia po odnowieniu (kliknięcie LPM anuluje bufor). Po zakończeniu pojedynczego uniku lub pary uników obowiązuje `DodgeCooldown = 0.35 s` (`GetDodgeCooldownRemaining()`).
- **Okno nietykalności:** `IsDodgeInvulnerable()` zwraca `true` w przedziale znormalizowanego postępu montażu `DodgeIFrameStart = 0.10` – `DodgeIFrameEnd = 0.75`.

---

## 4. Animacje bohatera (`UGrimVaultHeroAnimInstance`)

- Graf animacji budowany w czystym C++ (`FGrimVaultHeroAnimProxy`), bez Animation Blueprint:
  - `FGrimVaultLocomotionNode`: płynne mieszanie `Idle ↔ Walk ↔ Run` (`A_Warlord_Walking` przy `WalkSpeed = 135 uu/s` w skali klipu, `A_Warlord_Running` przy `RunSpeed = 405 uu/s`) na podstawie `Velocity.Size2D() / BodyScale` (z martwą strefą `< 5 uu/s`), z tempem klipu dopasowanym do rzeczywistej długości kroku (`0.6–1.65×`). Ruch tyłem do facingu odtwarza ten cykl wstecz (histereza ±0.15 wokół 90°), a ruch bokiem miesza klipy `A_Warlord_Strafe_Left/Right` (z Meshy „Cautious Crouch Walk”, tempo wg `StrafeSpeed = 200`) wagą zależną od składowej bocznej prędkości względem facingu.
  - `FAnimNode_Slot` (`DefaultSlot`): nakłada dynamiczne montaże ataku (`AttackPlayRate` z `UGrimVaultWeaponData`) oraz uniku (`A_Warlord_Roll_Dodge_3`).
  - `FGrimVaultPelvisLockNode` (węzeł wyjściowy): w przestrzeni komponentu utrzymuje translację `X/Y` kości `pelvis` w centrum kapsuły `(0, 0)` dla `Combat_Stance`, `Walking`, `Running` oraz `Roll_Dodge_3` (natychmiastowa blokada przy uniku), natomiast podczas ataku (`Left_Slash`) płynnie zwalnia blokadę (`bAllowSway`), zachowując naturalne przenoszenie ciężaru ciała bez ślizgania się stóp.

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
