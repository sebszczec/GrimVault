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
| Ruch kursorem | **LPM (klik / przytrzymanie)** | Wyznacza ścieżkę A* po siatce lochu (`DungeonPathfinder::FindPath`, odświeżanie co `0.15 s` przy trzymaniu) i prowadzi bohatera. Anuluje buforowany atak. |
| Ruch klawiaturą | **W / A / S / D** | Ruch względem obrotu kamery izometrycznej (`W` = w górę ekranu). Anuluje bieżącą ścieżkę z LPM. |
| Bieg / Chód | **Left Shift** | Przełącza prędkość między `WalkSpeed = 600 uu/s` a `RunSpeed = 1400 uu/s`. |
| Atak | **PPM (klik / przytrzymanie)** | Zatrzymuje ruch, obraca bohatera do punktu pod kursorem i atakuje. Przytrzymanie lub kliknięcie od połowy zamachu (`AttackBufferStart = 0.5`) kolejkuje kolejny cios. |
| Zmiana broni | **1 / 2 / 3** (lub NumPad) | Przełącza miecz z tablicy `Weapons` (`DA_Sword_01..03`), zablokowane podczas trwania ataku. |
| Skok | **Spacja** | Standardowy skok (`JumpZVelocity = 600 uu/s`). |
| Tryb latania | **F** | Przełącza kolizję i `MOVE_Flying` (`Q/E` góra/dół, `1500` / `4000 uu/s`). Wrogowie ignorują gracza w trybie latania. |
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
- Trzymane w gnieździe `weapon_r` (`UStaticMeshComponent *Weapon`).
- `DA_Sword_01` (błyskawice), `DA_Sword_02` (mróz), `DA_Sword_03` (ogień) odpalają przypisane systemy Niagara (`AttackEffects`) oraz dynamiczne światło ostrza (`WeaponLight`) podczas trwania zamachu.

---

## 4. Animacje bohatera (`UGrimVaultHeroAnimInstance`)

- Graf animacji budowany w czystym C++ (`FGrimVaultHeroAnimProxy`), bez Animation Blueprint:
  - `FGrimVaultLocomotionNode`: płynne mieszanie `Idle ↔ Run` (lub `Idle ↔ Walk ↔ Run`) na podstawie `Velocity.Size2D() / BodyScale`, z tempem klipu dopasowanym do prędkości ruchu (`0.5–2.0×`).
  - `FAnimNode_Slot` (`DefaultSlot`): nakłada dynamiczne montaże ataku z `PlaySlotAnimationAsDynamicMontage` (`AttackPlayRate` z `UGrimVaultWeaponData`).

---

## 5. Interfejs HUD (`AGrimVaultHUD`)

- **Dolny pasek akcji:** gotycka kula życia (**Health**) po lewej i kula many (**Mana**) po prawej z płynnym wskaźnikiem straty (`HealthTrail` / `ManaTrail`), tooltipem po najechaniu oraz 5 slotami umiejętności w centrum.
- **Paski życia wrogów:** wyświetlają się nad głowami wrogów rannych, wskazanych kursorem lub aktywnie walczących w pobliżu (`1200 uu`).
- **Minimapa (prawy górny róg):** mgła wojny z promieniem odkrywania `RevealRadius = 6` kafelków, obraca się zgodnie z kamerą, oznacza pochodnie oraz schody góra/dół; resetuje się przy `R`.
- **Licznik FPS (lewy górny róg):** odświeżany 4×/s.

---

## 6. Komendy konsoli debugowej (`AGrimVaultPlayerController`)

- `HeroSetHealth <Value>` — ustawia `Health` bohatera (test kuli życia w HUD).
- `HeroSetMana <Value>` — ustawia `Mana` bohatera (test kuli many w HUD).
- `HeroSetDamage <Value>` — ustawia bazowe `BaseDamage` bohatera (np. `HeroSetDamage 90` pozwala zabić golema jednym ciosem).
