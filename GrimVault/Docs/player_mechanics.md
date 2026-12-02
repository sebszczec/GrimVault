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
| Prędkość ruchu | *(brak biegu)* | Jedna prędkość `BaseWalkSpeed = 600 uu/s`, skalowana tylko przez modyfikatory ze sprzętu (`MoveSpeedModifiers`, `BaseMaxAcceleration = 4200`, `BaseBrakingDeceleration = 5600`, zwrot `1140°/s`). |
| Atak mieczem (LMB) | **LPM (klik / przytrzymanie)** lub **LPM na slocie ataku** | Zatrzymuje ruch i wykonuje cięcie w stronę kursora: `FindAttackTarget()` wybiera najbliższego żywego wroga w stożku `AutoAimHalfAngle` wokół kierunku do kursora (do `AutoAimRange`), a bez wroga celuje w punkt kursora. Przytrzymanie LPM lub ponowne kliknięcie od połowy zamachu (`AttackBufferStart = 0.5`) kolejkuje kolejny cios. |
| Elemental Strike (Slot 1) | **1 (klik / przytrzymanie)** | Magiczne rozszerzenie ciosu mieczem (koszt `20` many): wyzwala falę błyskawic (`AGrimVaultElementalStrikeWave`) rozchodzącą się przed bohaterem na dystans (`ElementalStrikeRange = 920 uu`, kąt połówkowy `45°` — stożek `90°`), zadającą wrogom obrażenia typu `Lightning` równe `obrażenia fizyczne × 1.5` (z osobnym rzutem na crit). Gdy brakuje many (`Mana < 20`), bohater automatycznie wykonuje zwykły atak mieczem. |
| Unik (Roll Dodge) | **PPM (klik)** | Wykonuje fizyczny przewrót w kierunku `W/A/S/D` (bez klawisza: w stronę kursora) (`A_Warlord_Roll_Dodge_3`). Obsługiwany bezpośrednio w `InputKey` (`IE_Pressed` i `IE_DoubleClick`, działa także przy kursorze nad HUD). Natychmiast przerywa aktywny atak (*dodge-cancel*); klik PPM od `DodgeBufferStart = 0.05` kolejkuje 2. szybki unik bezpośrednio po pierwszym (`MaxChainedDodges = 2`). |
| Zmiana broni | *(wyłączona pod 1/2/3)* | Bohater startuje z mieczem `DA_Sword_01`. Skróty klawiszowe `1/2/3` zmiany mieczy zostały wyłączone; metoda `EquipWeapon(int32)` pozostaje w C++ na potrzeby przyszłego systemu ekwipunku. |
| Tryb latania | **F** | Przełącza kolizję i `MOVE_Flying` (`Q/E` góra/dół, `1500` / `4000 uu/s`). Przerywa aktywny unik; wrogowie ignorują gracza w trybie latania. |
| Przebudowa lochu | **R** (lub „Restart level” w menu pauzy) | Czyści wrogów, przebudowuje poziom z `.level.json`, ustawia gracza na starcie i spawnuje nowe jednostki. |
| Menu pauzy | **Esc** (w edytorze, w Play, także **P**) | Pauzuje grę i otwiera `SGrimVaultPauseMenu` (sekcja 5). |

### Gamepad (układ Xbox)

Ostatnio użyte urządzenie decyduje o celowaniu: ruch/przycisk gamepada ukrywa kursor i włącza celowanie stickiem, ruch lub klik myszy przywraca kursor (`AGrimVaultPlayerController::IsUsingGamepad()`, `AGrimVaultCharacter::GetAimPoint()`).

| Akcja | Gamepad |
|---|---|
| Ruch (względem kamery) | **Lewy drążek** |
| Celowanie / obrót | **Prawy drążek** (bez niego bohater patrzy w stronę ruchu) |
| Atak (przytrzymanie = kolejne cięcia) | **X** |
| Elemental Strike (przytrzymanie = kolejne użycia; bez many zwykły atak) | **RT** |
| Unik | **B** |
| Tryb latania / góra-dół | **Y** / **D-pad ←→** |
| Zoom kamery | **D-pad ↑↓** |
| Widok mapy | **Select (Back)** |
| Menu pauzy (z niego także okno postaci) | **Start** |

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

### Atrybuty i statystyki pochodne (`UGrimVaultStatsComponent`)
Wszystkie wzory są w jednym miejscu: `GrimVaultStatsComponent.cpp`. Bohater ma 4 atrybuty (**STR, DEX, MAG, VIT**, start `10`), poziom `1–50` i `+5` punktów na poziom (`AllocatePoint`). Bonusy liczone są od punktów ponad start, `P = atrybut − 10`, więc poziom 1 bez sprzętu daje dawny balans (25 dmg, 100 HP, 100 many). Sprzęt dodaje modyfikatory `FGrimVaultStatModifier` (`Flat`, `Pct`, `More`) w nazwanych źródłach (`SetModifiers("Weapon", …)`, `Gear_<slot>`; szczegóły w podsekcji „Jak poziom i sprzęt wpływają na charakterystyki”), a stat końcowy to `(Base + ΣFlat) × (1 + ΣPct) × Π(1 + More)`. `UGrimVaultWeaponData::Modifiers` jest nakładane jako źródło `"Weapon"` przez `EquipWeapon()`.

| Statystyka | Wzór bazowy | Poziom 1 |
|---|---|---|
| Życie | `40 + 6·VIT + 4·(Level−1)` | 100 |
| Regeneracja życia (po 5 s bez obrażeń) | `0.5 + 0.05·P_VIT` /s | 0.5 |
| Mana | `40 + 6·MAG + 2·(Level−1)` | 100 |
| Regeneracja many | `1 + 0.2·P_MAG` /s | 1.0 |
| Moc czarów | `1 + 0.02·P_MAG` | ×1.0 |
| Mnożnik obrażeń | `1 + 0.02·P_STR` | ×1.0 |
| Szansa na crita | `5% + 0.25%·P_DEX`, cap 75% | 5% |
| Mnożnik crita | `1.5 + 0.005·P_STR`, cap ×4 | ×1.5 |
| Szybkość ataku | `(1 + 0.01·P_DEX)(1 + ΣPct)`, `[0.5, 2.5]`, mnoży `AttackPlayRate` broni | ×1.0 |
| Prędkość ruchu | `+0.2%·P_DEX` jako slot `"Attributes"` w `MoveSpeedModifiers` | 0% |
| Cooldown uniku | `×(1 − min(0.30, 0.2%·P_DEX))` | ×1.0 |
| Armor | `ΣGear·(1+ΣPct) + P_VIT` | 0 |
| Odporność na ogień | `ΣGear + 0.3%·P_VIT`, cap 75% | 0% |
| Odporność na lód | `ΣGear`, cap 75% | 0% |
| Odporność na błyskawice | `ΣGear`, cap 75% | 0% |
| Odporność na truciznę | `ΣGear`, cap 75% | 0% |

- **Obrona:** `Reduction = Armor / (Armor + 50 + 15·EnemyLevel)` (cap 75%), `Taken = max(1, Raw·(1 − Reduction))`. Obrażenia żywiołowe (`EGrimVaultDamageType`: `Fire`, `Ice`, `Lightning`, `Poison`) omijają Armor i podlegają tylko odporności na swój żywioł: `Taken = max(1, Raw·(1 − Resist))` (`GetResist(Type)`). Dziś w grze zadają je tylko źródła ognia (kałuże lawy, wymioty golema); lód, błyskawice i trucizna są gotowe pod przyszłych wrogów i pułapki. Odporność na ogień dodatkowo rośnie z VIT, pozostałe pochodzą wyłącznie ze sprzętu. `EnemyLevel` to pole `AGrimVaultEnemy` (domyślnie 1).
- **Komendy:** `HeroSetStat <STR|DEX|MAG|VIT> <n>`, `HeroSetLevel <n>`, `HeroPrintStats`. Test wzorów: automation test `GrimVault.Stats.Formulas`; test plecaka i punktów: `GrimVault.Inventory.EquipAndLevelUp`.

### Doświadczenie i awans (XP)
Wszystkie wzory są w `UGrimVaultStatsComponent` (stałe w `GrimVaultStatsComponent.cpp`), nagroda przyznawana jest w `AGrimVaultEnemy::Die()`.

- **XP do następnego poziomu:** `Need(L) = round(100 · L^1.8)`. Krzywa potęgowa, każdy poziom wyraźnie droższy od poprzedniego.
- **XP za potwora:** `XP = max(1, round(12 · ML^1.5 · EnemyXpMult · LevelFactor))`, gdzie `ML` to `AGrimVaultEnemy::EnemyLevel`, a `EnemyXpMult` to `ExperienceMultiplier` (domyślnie 1; zarezerwowane na elity, bossów i poziomy trudności).
- **Różnica poziomów (`D = poziom bohatera − ML`):** bohater silniejszy (`D > 0`): `LevelFactor = max(0.05, 1 − 0.15·D)`; potwór silniejszy (`D < 0`): `LevelFactor = 1 + 0.10·min(5, −D)` (max ×1.5). Dzięki temu nie da się szybko podnosić poziomu na słabych potworach.
- **Awans:** `AddExperience()` odejmuje `Need(L)` tak długo, jak starcza XP (jedna nagroda może dać kilka poziomów, reszta przechodzi na kolejny poziom). Każdy poziom daje `+5` punktów atrybutów, a delegat `OnLevelUp` napełnia życie i manę (`AGrimVaultCharacter::HandleLevelUp`). Na poziomie 50 XP się zatrzymuje (pasek pełny). `SetLevel` (komenda `levelup`, `HeroSetLevel`) zeruje XP bieżącego poziomu. XP dostaje bohater za każdą śmierć potwora (także po `KillAllEnemies`).

| Poziom bohatera | XP do następnego poziomu | XP za potwora tego samego poziomu | Zabójstw na poziom |
|---|---|---|---|
| 1 | 100 | 12 | 9 |
| 5 | 1 811 | 134 | 14 |
| 10 | 6 310 | 380 | 17 |
| 25 | 32 880 | 1 500 | 22 |
| 49 | 110 300 | 4 116 | 27 |

- **HUD:** cienki pasek XP (`AGrimVaultHUD::DrawExperienceBar`) pod paskiem akcji, na szerokość paska akcji, z podziałką co 10%. Po najechaniu kursorem pokazuje „Level N, XP x / y (z%)”. Po awansie przez 2,5 s widać napis „LEVEL UP!”. Postęp jest też w oknie postaci (wiersz „Experience”).
- **Komendy konsoli:** `xp` (poziom i postęp), `givexp <n>` (daje `n` XP).
- **Test:** `GrimVault.Stats.Experience`.

### Jak poziom i sprzęt wpływają na charakterystyki

**Poziom (`1–50`).** Każdy poziom daje `+5` punktów atrybutów (`AllocatePoint` wydaje 1 punkt na +1 do STR/DEX/MAG/VIT; poziom 50 = 245 punktów) oraz bezpośrednio `+4` życia i `+2` many. Wydane punkty nie przepadają przy obniżeniu poziomu ponad to, co poziom przyznaje (`SetLevel`). Poziom nie zmienia obrażeń ani pancerza bezpośrednio, ale `EnemyLevel` wroga osłabia pancerz (patrz Obrona).

**Atrybuty (bonus liczony od `P = atrybut − 10`; atrybut = baza + punkty + sprzęt):**

| Atrybut | Co zwiększa |
|---|---|
| STR | obrażenia `+2%`/pkt, mnożnik crita `+0.005`/pkt |
| DEX | szansa na crita `+0.25%`/pkt, szybkość ataku `+1%`/pkt, prędkość ruchu `+0.2%`/pkt, krótszy cooldown uniku `−0.2%`/pkt (max −30%) |
| MAG | mana `+6`/pkt, regeneracja many `+0.2/s`/pkt, moc czarów `+2%`/pkt |
| VIT | życie `+6`/pkt, regeneracja życia `+0.05/s`/pkt, pancerz `+1`/pkt, odporność na ogień `+0.3%`/pkt |

**Sprzęt.** Założony przedmiot wstawia swoje modyfikatory (`FGrimVaultStatModifier`: `Flat`, `Pct`, `More`) do `UGrimVaultStatsComponent` jako osobne źródło: `Gear_Helm`, `Gear_Chest`, `Gear_Gloves`, `Gear_Boots`, `Gear_Ring1`, `Gear_Ring2`, `Gear_Amulet` (a broń jako `Weapon`). Zdjęcie przedmiotu usuwa źródło. Modyfikatory ze wszystkich źródeł są sumowane, a to, które pola modyfikatora działają, zależy od statystyki:

| Statystyka modyfikatora | `Flat` | `Pct` | `More` |
|---|:-:|:-:|:-:|
| STR, DEX, MAG, VIT | ✔ (przed bonusami z atrybutu) | ✔ | ✔ |
| MaxLife, MaxMana | ✔ | ✔ | ✔ |
| Damage | ✔ (dodawane do `BaseDamage + Weapon.Damage`) | ✔ (razem z `0.02·P_STR`) | ✔ |
| AttackSpeed | – | ✔ | ✔ |
| SpellPower | – | ✔ | ✔ |
| MoveSpeed | – | ✔ (dodawane do `0.2%·P_DEX`) | – |
| Armor | ✔ | ✔ (tylko do wartości ze sprzętu, nie do VIT) | – |
| CritChance, CritMultiplier, LifeRegen, ManaRegen | ✔ | – | – |
| FireResist, IceResist, LightningResist, PoisonResist | ✔ (`0.20` = 20%) | – | – |

Ważne zależności: atrybut ze sprzętu (np. `+3 STR` z rękawic) zwiększa też wszystkie statystyki z niego wynikające (obrażenia, crit), a modyfikator `Flat` na `Damage` jest mnożony przez bonusy `Pct`. Wszystkie końcowe wartości podlegają capom z tabeli powyżej (crit 75%, mnożnik ×4, redukcja i odporności 75%, szybkość ataku `[0.5, 2.5]`).

**Przedmioty testowe** (`give <id>`, `FGrimVaultItem::MakeTestItem`): `helm` Iron Helm (`+15` Armor, `+2` VIT), `chest` Plate Cuirass (`+40` Armor), `gloves` Gauntlets (`+8` Armor, `+3` STR), `boots` Swift Boots (`+6` Armor, `+10%` prędkości ruchu), `ring` Sapphire Ring (`+4` MAG, `+3%` crita), `amulet` Ember Amulet (`+20%` odporności na ogień).

### Obrażenia (`Damage`) i detekcja trafień mieczem
- **Obrażenia ciosu (`GetDamage()` / `RollHitDamage()`):**
  $$\text{Hit} = (\text{BaseDamage} + \text{Weapon.Damage} + \Sigma\text{Flat}) \times (1 + 0.02\,P_{STR} + \Sigma\text{Pct}) \times \Pi(1+\text{More}) \times (\text{crit}\ ?\ \text{CritMultiplier} : 1)$$
  - Crit jest rzucany osobno dla każdego trafionego wroga.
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
- **Animacja i synchronizacja z kapsułą:** odtwarza montaż `A_Warlord_Roll_Dodge_3` (`DodgePlayRate = 1.85f`, ok. `0.88 s`) z korektą obrotu `DodgeAnimYawOffset = 45.0°`, płynnie wygaszaną przed końcem montażu (`SmoothStep(0.55, 0.82)`). Kość `pelvis` jest wyśrodkowana w płaszczyźnie `XY` przez `FGrimVaultPelvisLockNode`, co eliminuje zarówno dryf w `A_Warlord_Roll_Dodge_3`, jak i przeskok przy przejściu do `Combat_Stance`. Przemieszczenie na dystansie `DodgeDistance = 312.0 uu` (~`1.56` kafelka) realizowane jest deterministycznie metodą `SafeMoveUpdatedComponent` w oknie ruchu `0.08–0.72` (podczas fazy wstawania stopy stoją już stabilnie na ziemi) — postać zostaje dokładnie w miejscu zakończenia przewrotu, a przy zderzeniu na wprost ze ścianą lub centralnie z wrogiem turla się w miejscu (bez ślizgania się na boki i bez przenikania).
- **Dodge-cancel, buforowanie i cooldown:** uruchomienie uniku natychmiast przerywa bieżący atak mieczem (`AttackMontage`) i gasi efekty ostrza. Kliknięcie **PPM** podczas trwania 1. uniku (od `DodgeBufferStart = 0.05` postępu montażu) buforuje 1 kolejny unik (`MaxChainedDodges = 2`), który odpala się natychmiast po zakończeniu pierwszego bez przerwy na cooldown; ponadto kliknięcie na `0.25 s` przed końcem cooldownu (`DodgeCooldownBufferWindow`) buforuje unik do natychmiastowego odpalenia po odnowieniu (kliknięcie LPM anuluje bufor). Po zakończeniu pojedynczego uniku lub pary uników obowiązuje `DodgeCooldown = 0.35 s` (`GetDodgeCooldownRemaining()`).
- **Okno nietykalności:** `IsDodgeInvulnerable()` zwraca `true` w przedziale znormalizowanego postępu montażu `DodgeIFrameStart = 0.10` – `DodgeIFrameEnd = 0.75`.
- **Nagrody za unik (bez kar za nieużycie):**
  - *Premia po przewrocie:* po zakończeniu uniku `GrantEmpower(RollEmpowerWindow = 0.6 s, RollEmpowerDamageMult = 1.25)` zwiększa obrażenia ciosów (`RollHitDamage()`).
  - *Perfect dodge:* trafienie wroga (`AGrimVaultEnemy` jako instigator), które wpadło w okno i-frames, raz na unik resetuje cooldown i łańcuch uników (`NextDodgeAllowedTime = 0`) oraz daje na `PerfectDodgeEmpowerWindow = 2.0 s` obrażenia ×`PerfectDodgeDamageMult = 1.5` i szybkość ataku ×`PerfectDodgeAttackSpeedMult = 1.3`. Silniejsza premia nie jest nadpisywana słabszą.

---

## 4. Animacje bohatera (`UGrimVaultHeroAnimInstance`)

- Graf animacji budowany w czystym C++ (`FGrimVaultHeroAnimProxy`), bez Animation Blueprint:
  - `FGrimVaultLocomotionNode`: płynne mieszanie `Idle ↔ Walk ↔ Run` (`A_Warlord_Walking` przy `WalkSpeed = 135 uu/s` w skali klipu, `A_Warlord_Running` przy `RunSpeed = 405 uu/s`) na podstawie `Velocity.Size2D() / BodyScale` (z martwą strefą `< 5 uu/s`), z tempem klipu dopasowanym do długości kroku (`ComputePlayRate`: liniowo do `1.75×`, miękka kompresja do `MaxLocomotionPlayRate = 2.5×`). Ruch tyłem do facingu odtwarza ten cykl wstecz (histereza ±0.15 wokół 90°), a ruch bokiem płynnie crossfaduje osobne klipy `A_Warlord_Strafe_Left` (`StrafeLeftSpeed = 120`) i `A_Warlord_Strafe_Right` (`StrafeRightSpeed = 100`) z niezależnymi wagami i fazami (`SmoothStep(0.40, 0.85)`, miękka kompresja do `MaxStrafePlayRate = 2.65×`).
  - `FAnimNode_Slot` (`DefaultSlot`): nakłada dynamiczne montaże ataku (`AttackPlayRate` z `UGrimVaultWeaponData`) oraz uniku (`A_Warlord_Roll_Dodge_3`).
  - `FGrimVaultPelvisLockNode`: w przestrzeni komponentu utrzymuje translację `X/Y` kości `pelvis` w centrum kapsuły `(0, 0)` dla `Combat_Stance`, `Walking`, `Running` oraz `Roll_Dodge_3` (natychmiastowa blokada przy uniku, utrzymywana aż do pełnego wygaszenia montażu uniku), natomiast podczas ataku (`Left_Slash`) oraz śmierci płynnie zwalnia blokadę (`bAllowSway`), zachowując naturalne przenoszenie ciężaru ciała bez ślizgania się stóp.
  - `FGrimVaultDeathNode` (węzeł wyjściowy): gdy `bDead == true`, płynnie miesza (`0.15 s`) pozę do `A_Warlord_Dying_Backwards` i zatrzymuje ją na ostatniej klatce aż do `Revive()`.

---

## 5. Interfejs HUD (`AGrimVaultHUD`)

- **Dolny pasek akcji:** gotycka kula życia (**Health**) po lewej i kula many (**Mana**) po prawej z płynnym wskaźnikiem straty (`HealthTrail` / `ManaTrail`), tooltipem po najechaniu, slotami myszy (**LMB/X** `Sword Attack`, **RMB/B** `Roll Dodge`) oraz 5 slotami umiejętności w centrum:
  - **Slot 1 (`Elemental Strike`, klawisz `1` / `RT`):** wyświetla ikonę `T_UI_Skill_ElementalStrike`, koszt many (`20`, niebieski lub czerwony przy braku many), przyciemnia się poniżej progu many, podświetla elektryczną ramką podczas aktywacji i pokazuje tooltip z aktualnymi obrażeniami błyskawic (`150% Phys`) oraz informacją o przejściu na zwykły atak przy braku many.
- **Paski życia wrogów:** wyświetlają się nad głowami wrogów rannych, wskazanych kursorem lub aktywnie walczących w pobliżu (`1200 uu`).
- **Liczby obrażeń (`AGrimVaultHUD::AddDamageNumber` / `DrawDamageNumbers`):** po trafieniu nad postacią pojawia się liczba, która przez 0,9 s unosi się i zanika. Nad bohaterem jest czerwona i pokazuje obrażenia po pancerzu i odporności. Nad wrogiem jest jasna dla ciosów fizycznych (pomarańczowa i z „!” przy krytyku) oraz jasnoniebieska/cyjanowa dla błyskawic (`EnemyLightning` / `EnemyLightningCrit` z „!”). Kolejne tiki ognia (lawa, strumień golema) sumują się w jedną liczbę (odstęp do 0,45 s, maksymalnie przez 1 s). Unik w oknie nietykalności nic nie pokazuje; `R` czyści liczby.
- **Minimapa (prawy górny róg):** mgła wojny z promieniem odkrywania `RevealRadius = 6` kafelków, obraca się zgodnie z kamerą, oznacza pochodnie oraz schody góra/dół; resetuje się przy `R`.
- **Pasek doświadczenia:** cienki pasek na samym dole ekranu pod paskiem akcji (patrz „Doświadczenie i awans”).
- **Licznik FPS (lewy górny róg):** odświeżany 4×/s.
- **Okno postaci** (`SGrimVaultCharacterWindow`, otwierane przez `AGrimVaultPlayerController::ToggleCharacterWindow`): dwie zakładki ze wspólnym panelem statystyk po prawej (`SGrimVaultStatsPanel`: atrybuty, obrażenia, krytyk, szybkość ataku, życie, mana, pancerz z redukcją, odporności na ogień, lód, błyskawice i truciznę, bonus prędkości ruchu; wartości odczytywane na żywo).
  - **Karta postaci (`C`):** poziom, nieprzydzielone punkty i przyciski `+` przy STR/DEX/MAG/VIT (`UGrimVaultStatsComponent::AllocatePoint`).
  - **Wyposażenie (`I`):** sloty Helm, Amulet, Chest, Gloves, Ring ×2, Boots oraz plecak 8×5 (`UGrimVaultInventoryComponent`); klik w plecaku zakłada przedmiot, klik w slocie zdejmuje go; tooltip pokazuje modyfikatory. Założony przedmiot zasila `SetModifiers("Gear_<slot>")`. Broń nadal pochodzi z `DA_Sword_*` (brak slotu broni).
  - **Sterowanie:** `C` / `I` otwierają odpowiednią zakładkę, ten sam klawisz zamyka okno, `Tab` przełącza zakładki, `Esc` zamyka. Gamepad: otwierane z menu pauzy („Character”), `LB`/`RB` zmieniają zakładkę, D-pad/gałka nawigują, `A` wybiera, `B` lub `Start` zamyka. Podczas otwarcia wejście trafia do okna (jak w konsoli). Otwarte przez `C`/`I` nie pauzuje gry; otwarte z menu pauzy zostawia ją spauzowaną i po zamknięciu wraca do menu.

### Menu pauzy i ustawienia (`SGrimVaultPauseMenu`)
- **Otwieranie:** `Esc` / `Start` (w edytorze też `P`, bo `Esc` kończy Play). Nawigacja: góra/dół wybiera wiersz, lewo/prawo zmienia wartość, `Enter`/`A` zatwierdza, `Esc`/`B` cofa o poziom, `Start` wznawia grę. Działa na ekranie śmierci.
- **Główne pozycje:** Resume, Character, Graphics, Audio, Controls, Gameplay & HUD, Restart level (jak `R`: poziom, XP i ekwipunek zostają), Quit game. Restart i wyjście wymagają potwierdzenia.
- **Graphics:** tryb okna i rozdzielczość (przycisk „Apply display changes”; bez potwierdzenia w 15 s wracają poprzednie), VSync, limit FPS, preset jakości i osobne grupy skalowalności, skala renderowania TSR (Auto lub 50–100%), sprzętowy ray tracing Lumen, motion blur, ziarno filmowe, jasność (przesunięcie ekspozycji), reset ustawień obrazu. W Play w edytorze tryb okna i rozdzielczość są wyłączone.
- **Audio:** głośność ogólna, muzyka, efekty (ambient i dźwięki UI to efekty). Klasy dźwięku powstają w C++ (`GrimVaultAudio`).
- **Controls:** podgląd klawiszy i przycisków pada (bez zmiany przypisań).
- **Gameplay & HUD:** licznik FPS, liczby obrażeń, paski życia wrogów, minimapa, liczby na kulach.
- **Zapis:** `UGrimVaultGameUserSettings` w `GameUserSettings.ini` (sekcja `[/Script/GrimVault.GrimVaultGameUserSettings]`), przy wyjściu ze strony i zamknięciu menu.
- **Test (nie w Shipping):** `-PauseMenuShot=Root,Graphics,Audio,Key=Gamepad_Special_Right,...` otwiera strony (zrzuty w `Saved/PauseMenuShots`) lub wciska klawisze, loguje stan i zamyka grę.

---

## 6. Komendy konsoli debugowej (`AGrimVaultPlayerController`)

### Konsola developerska w grze (`~`)
- Tylda otwiera i zamyka własną konsolę (`UGrimVaultConsole` + widget Slate `SGrimVaultConsole`; zamknięcie także klawiszem `Esc`). Konsola silnika pod tyldą jest wyłączona (`DefaultInput.ini`). Podczas otwarcia wejście trafia do konsoli, bohater się nie rusza. Strzałki góra/dół przeglądają historię poleceń.
- `help` — lista komend. `stats` — statystyki bohatera (ten sam tekst co `HeroPrintStats`).
- `levelup [n]` — podnosi poziom bohatera o `n` (domyślnie 1, max poziom 50) i wypisuje poziom oraz liczbę nieprzydzielonych punktów atrybutów.
- `xp` — poziom i postęp doświadczenia. `givexp <n>` — daje `n` XP (awansuje, jeśli starczy).
- `give <helm|chest|gloves|boots|ring|amulet>` — dodaje testowy przedmiot do plecaka (`FGrimVaultItem::MakeTestItem`).
- Nowa komenda: `RegisterCommand(Nazwa, Opis, Lambda)` w `UGrimVaultConsole::RegisterBuiltinCommands()`.

### Komendy `Exec` (wywoływane przez `PlayerController->ConsoleCommand`)
- `HeroSetStat <STR|DEX|MAG|VIT> <n>`, `HeroSetLevel <n>`, `HeroPrintStats` — patrz sekcja 3.

- `HeroSetHealth <Value>` — ustawia `Health` bohatera (test kuli życia w HUD).
- `HeroSetMana <Value>` — ustawia `Mana` bohatera (test kuli many w HUD).
- `HeroSetDamage <Value>` — ustawia bazowe `BaseDamage` bohatera (np. `HeroSetDamage 90` pozwala zabić golema jednym ciosem).
- `HeroSetMoveSpeedBonus <Percent>` — ustawia tymczasowy bonus prędkości ruchu (np. `HeroSetMoveSpeedBonus 0.4` daje +40%, `0` usuwa bonus).

## Kule zdrowia i many

`AGrimVaultOrb`: czerwona kula leczy Życie, niebieska przywraca Manę (`OrbAmount` = 30). Podnoszona przez wejście; przy pełnym zasobie zostaje. Przy budowie poziomu `SpawnOrbs()` rozkłada `InitialOrbCount` (6) kul na losowych polach (min. 4 pola od startu), a zabity wróg zostawia kulę z szansą `OrbDropChance` (25%, 60% czerwona). Parametry w `AGrimVaultGameModeBase`.
