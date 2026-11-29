# Mechaniki Wrogów i FireGolema (Life, Walka, Śmierć, AI)

Współdzielony system życia, otrzymywania obrażeń, śmierci, animacji, spawnowania oraz sztucznej inteligencji przeciwników w GrimVault, działający w czystym C++ bez NavMesh i bez Animation Blueprints.

Zobacz też: [Mechaniki Gracza (Hero)](./player_mechanics.md).

---

## 1. Architektura systemu

| Plik | Rola |
|---|---|
| `AGrimVaultEnemy` ([GrimVaultEnemy.h](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultEnemy.h), [.cpp](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultEnemy.cpp)) | Abstrakcyjna klasa bazowa wroga (`ACharacter`). Posiada życie (`MaxHealth`, `Health` / Life), prędkości (`WalkSpeed`, `ChaseSpeed`), klipy animacji, obsługuje obrażenia (`ApplyDamage`), ataki (`StartAttack` z dynamicznym montażem) oraz śmierć (`Die` + wirtualny hook `OnDied`). |
| `UGrimVaultEnemyAIComponent` ([GrimVaultEnemyAIComponent.h](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultEnemyAIComponent.h), [.cpp](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultEnemyAIComponent.cpp)) | **Współdzielony „mózg” wrogów**. Zarządza maszyną stanów (`Idle`, `Chasing`, `Attacking`, `Returning`, `Dead`), percepcją gracza, linią wzroku przez drzwi, ścieżkowaniem A* (`DungeonPathfinder`), lokalną separacją między wrogami oraz logiką rezygnacji z pościgu (leash). |
| `UGrimVaultEnemyAnimInstance` ([GrimVaultEnemyAnimInstance.h](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultEnemyAnimInstance.h), [.cpp](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultEnemyAnimInstance.cpp)) | Współdzielony graf animacji w C++ (`FGrimVaultEnemyAnimProxy`): `FGrimVaultLocomotionNode` (`Idle ↔ Walk ↔ Run` normalizowane przez skalę mesha) → `DefaultSlot` (montaże ataku) → `FGrimVaultEnemyDeathNode` (płynne przejście do `Dead` i zatrzymanie na ostatniej klatce). |
| `AGrimVaultFireGolem` ([GrimVaultFireGolem.h](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultFireGolem.h), [.cpp](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultFireGolem.cpp)) | Konkretna implementacja wroga (`SK_FireGolem`, `Life = 100`, 400 uu wysokości, pomarańczowa poświata `GlowLight`, atak wymiotowania lawą z paszczy zsynchronizowany z `A_FireGolem_Zombie_Scream`). |
| `AGrimVaultLavaPool` ([GrimVaultLavaPool.h](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultLavaPool.h), [.cpp](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultLavaPool.cpp)) | Segmenty ścieżki lawy rozlewane na posadzce w ślad za obrotem wymiotującego golema (`M_LavaPool_Decal` + `NS_LavaPoolEmbers`); współdzielony cooldown zapobiega kumulacji obrażeń na stykach segmentów. |
| `AGrimVaultHUD::DrawEnemyHealthBars` ([GrimVaultHUD.cpp](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Source/GrimVault/GrimVaultHUD.cpp)) | Rysuje pasek życia (`Life`) i nazwę nad wrogiem, gdy wróg jest ranny, wskazany kursorem lub walczy w pobliżu gracza. |
| `ADungeonLevelActor::GetMarkerLocations` ([DungeonLevelActor.h](file:///C:/Users/sebsz/source/repos/Grimvault/GrimVault/Plugins/DungeonLoader/Source/DungeonLoader/Public/DungeonLevelActor.h)) | Udostępnia pozycje wszystkich markerów z `.level.json` (np. `monster_pack`), z których `AGrimVaultGameModeBase::SpawnEnemies` tworzy po 1 wrogu na punkt spawnu. |

---

## 2. Maszyna stanów (`EGrimVaultEnemyState`)

```mermaid
stateDiagram-v2
    [*] --> Idle : Spawn na monster_pack
    Idle --> Chasing : Wykryto gracza (Wzrok + LOS / Bliskość / Obrażenia)
    Chasing --> Attacking : Dystans <= AttackRange (450 uu dla FireGolema) + LOS + brak cooldownu
    Attacking --> Chasing : Koniec montażu ataku i gracz w zasięgu
    Attacking --> Returning : Gracz uciekł, lata (F) lub nie żyje
    Chasing --> Returning : Leash (LoseAggroRadius / MaxLeashDistance + oddalenie / HardLeashDistance / LostSight)
    Returning --> Idle : Dotarcie do HomeLocation
    Returning --> Chasing : Ponowne wykrycie (blisko z LOS od razu lub po ReturnReaggroGrace)
    Idle --> Dead : HP <= 0
    Chasing --> Dead : HP <= 0
    Attacking --> Dead : HP <= 0
    Returning --> Dead : HP <= 0
```

---

## 3. Szczegóły działania inteligencji (AI)

### Wykrywanie gracza (`Idle` / `Returning`)
- Percepcja uruchamia się co `PerceptionInterval` (`0.15 s`), z losowym przesunięciem fazowym w `BeginPlay`, aby wrogowie nie wykonywali śladów w tej samej klatce.
- Gracz w trybie latania (`F` / `IsFlying()`) lub martwy (`!IsAlive()`) jest całkowicie ignorowany.
- **Wzrok (`AggroRadius = 1400 uu` = 14 m / 7 kafelków):** dystans 2D `<= AggroRadius` i czysta linia wzroku (`HasLineOfSight`).
  - Ponieważ skrzydła drzwi `AGrimVaultDoor` mają wyłączoną kolizję (`NoCollision`), `IsBlockedByClosedDoor` sprawdza przecięcie odcinka wzroku z `Door->GetDoorwayBox()` dla każdych drzwi z `Door->IsClosed()`. Dzięki temu **wrogowie nie widzą gracza przez zamknięte drzwi**.
  - `LineTraceSingleByChannel` na kanale `ECC_Visibility` na wysokości `EyeHeightOffset` (`+60 uu`, poniżej nadproża drzwi 400 uu), z ignorowaniem aktorów `APawn`. Stosowany jest ślad centralny oraz dwa boczne (`±45 uu`), aby ościeżnice drzwi i narożniki nie zrywały linii wzroku, gdy gracz jest nadal widoczny.
- **Bliskość (`ProximityAggroRadius = 350 uu` = 3.5 m):** jeśli gracz podejdzie bardzo blisko np. za rogiem, brak zamkniętych drzwi i krótka ścieżka w `DungeonPathfinder` (`<= 1.8 × ProximityAggroRadius`) aktywują pościg. Podczas aktywnego pościgu działa szersza świadomość bliskiego celu (`CloseChaseRadius = 600 uu`), aby chwilowe zasłonięcie przez filar lub framugę nie zrywało kontaktu.
- **Prowokacja obrażeniami:** wywołanie `ApplyDamage` natychmiast przełącza żywego wroga w `Chasing` (chyba że trwa twardy powrót `bHardLeash`). Wyjątkiem jest stan `Attacking`: trafienie nie przerywa ataku ani nie uruchamia ruchu, a o dalszym stanie decyduje `NotifyAttackFinished` po animacji (inaczej wróg ślizgałby się za graczem w pozie ataku).

### Pościg (`Chasing`) i nawigacja
- Wróg porusza się z prędkością `ChaseSpeed` (`520 uu/s` dla FireGolema — wolniej niż chód bohatera `600 uu/s` i sprint `1400 uu/s`, więc gracz zawsze może uciec).
- Nawigacja opiera się na `DungeonPathfinder::FindPath` (A* na siatce kafelków omijające ściany i schody/zapadnię `AGrimVaultPit`), odświeżana co `RepathInterval` (`0.3 s`) lub gdy cel przesunie się o `> 150 uu`.
- **Separacja między wrogami:** w promieniu `SeparationRadius` (`200 uu`) żywi przeciwnicy odpychają się delikatnie z wagą `SeparationWeight` (`0.6`), żeby nie nakładać się w drzwiach i korytarzach.
- Ponieważ `AGrimVaultDoor` reaguje na dowolnego `APawn`, ścigający wróg sam otwiera drzwi na swojej drodze.

### Rezygnacja z pościgu (Leash) i powrót (`Returning`)
Pościg zostaje przerwany i wróg przechodzi do `Returning` (pieszo z prędkością `WalkSpeed = 280 uu/s`), gdy zajdzie którykolwiek z warunków:
1. **Ucieczka na dystans (`LoseAggroRadius = 2200 uu` = 22 m):** histereza względem `AggroRadius` (`1400 uu`) zapobiega migotaniu stanów.
2. **Dwustopniowy leash od spawnu:**
   - **Miękki limit (`MaxLeashDistance = 3600 uu` = 36 m):** przerywa pościg tylko wtedy, gdy gracz jednocześnie oddala się (`DistToTarget > 60% × AggroRadius`) lub zniknie z pola widzenia (`!bHasLOS`) — dzięki temu walka w pobliżu granicy pokoju nie urywa pościgu z bliska.
   - **Twardy limit (`HardLeashDistance = 5200 uu` = 52 m):** bezwzględny powrót do spawnu z flagą `bHardLeash` (blokuje ponowne aggro do czasu powrotu w okolice `45% × MaxLeashDistance`).
3. **Utrata wzroku (`LoseSightDuration = 4.0 s`):** po stracie świadomości celu wróg biegnie jeszcze do ostatniej znanej pozycji gracza (`LastKnownTargetLocation`). Po dotarciu na miejsce odświeża percepcję i jeśli nadal nie widzi gracza przez `1.0 s` (lub miną `4.0 s` bez kontaktu) — rezygnuje i wraca do `HomeLocation`.

Po powrocie w promień `ArriveDistance` (`60 uu`) od `HomeLocation`, wróg obraca się do wyjściowej rotacji `HomeRotation` i wraca do `Idle`.

### Atak (`Attacking`) — Wymiotowanie lawą FireGolema
- Wyzwalany w `Chasing`, gdy `bHasLOS == true`, `Dist2D <= AttackRange` (`450 uu` = 4.5 m środek–środek dla FireGolema, bazowo `280 uu`) oraz `AttackCooldownRemaining <= 0`.
- `AGrimVaultEnemy::StartAttack` zatrzymuje ruch, obraca postać w stronę celu i odtwarza `AttackAnim` (`A_FireGolem_Zombie_Scream`, `2.80 s`) jako dynamiczny montaż na slocie `DefaultSlot`.
- **Trzy fazy ataku w `AGrimVaultFireGolem`:**
  1. **Zamach (`0.00–0.33`, `0.00–0.92 s`):** golem śledzi gracza z prędkością `WindupTurnRate = 360°/s`, a `GlowLight` rozżarza się (`45 → 95 cd`) jako czytelny telegraf przed strumieniem.
  2. **Wymiotowanie (`0.33–0.68`, `0.92–1.90 s`):** z kości `headfront` (paszczy) odpalane są trzy systemy Niagara (`NS_LavaVomitCore`, `NS_LavaVomitDroplets`, `NS_LavaVomitSmoke`) oraz `VomitLight` (`55 cd`). Golem powoli obraca się za celem (`VomitTurnRate = 50°/s`), dzięki czemu da się go wyminąć unikiem, a podczas obrotu zostawia na posadzce **ścieżkę lawy** z segmentów `AGrimVaultLavaPool` (od `36%` animacji, do `6` segmentów o promieniu `115 uu` w odstępie min. `70 uu`; każdy rozlewa się `0.25 s`, pali `3.5 s` po `4 HP` co `0.35 s` ze wspólnym globalnym cooldownem bez kumulacji obrażeń na stykach, stygnie `1.2 s`). Sam strumień co `0.20 s` zadaje `5 HP` obrażeń w stożku (`VomitConeHalfAngle = 24°`, w zwarciu `<= 160 uu` poszerzonym do `45°`, zasięg narastający do `540 uu`) — maksymalnie ~`25 HP` z jednego strumienia, z blokowaniem przez ściany (`ECC_Visibility`) i zamknięte drzwi (`AGrimVaultDoor::IsClosed()`).
  3. **Powrót (`0.68–1.00`, `1.90–2.80 s`):** strumień jest wyłączany (wypuszczone cząsteczki naturalnie dolatują do ziemi), światła wracają do bazowej poświaty, a `RecoveryTurnRate = 90°/s`.
- Po zakończeniu montażu (`OnMontageBlendingOut`) ustawiany jest cooldown `AttackCooldown` (`1.6 s` dla FireGolema, bazowo `1.0 s`) i `NotifyAttackFinished` decyduje o kontynuacji pościgu albo powrocie. Śmierć golema w trakcie ataku (`OnAttackEnded(true)` w `Die()`) natychmiast odcina emisję strumienia.

### Życie (`Life`), obrażenia i śmierć (`Dead`)
- Każdy wróg ma `MaxHealth` i bieżące `Health` (`Life`), inicjalizowane w `BeginPlay()` na `MaxHealth`.
- **Pasek życia w HUD (`AGrimVaultHUD::DrawEnemyHealthBars`):** nad głową wroga wyświetla się pasek `Life` wraz z nazwą i licznikiem (`HP / MaxHP`), gdy wróg odniósł obrażenia, jest wskazany kursorem myszy lub walczy w zasięgu `1200 uu` od gracza.
- **Otrzymywanie obrażeń (`ApplyDamage`):** cios gracza (klawisz `1` / slot `1` HUD) lub komenda debugowa odejmuje `Amount` od `Health`. Jeśli wróg żyje, natychmiast przechodzi do pościgu (`NotifyDamaged`); gdy `Health <= 0`, wywołuje `Die()`.
- **Liczba obrażeń:** `ApplyDamage` pokazuje nad wrogiem pełną wartość trafienia (`AGrimVaultHUD::AddDamageNumber`), także dla ciosu zabijającego. Parametr `bCrit` zmienia tylko wygląd liczby. `KillAllEnemies` omija `ApplyDamage`, więc liczb nie pokazuje.
- **Śmierć (`Die()`):**
  1. Zatrzymuje bieżący montaż ataku i włącza `SetDead(true)` w `UGrimVaultEnemyAnimInstance` — płynne przejście (`0.15 s`) do `DeathAnim` (dla FireGolema `A_FireGolem_Dead`) i zatrzymanie pozy na ostatniej klatce.
  2. **Najpierw wyłącza ruch** (`StopMovementImmediately()` + `DisableMovement()`), a dopiero potem ustawia kolizję kapsuły na `NoCollision` (dzięki czemu zwłoki zostają na podłodze, ale nie blokują gracza ani drzwi).
  3. `AIComponent->NotifyDied()` wyłącza tick AI, a `OnDied()` wygasza efekty dodatkowe (w `AGrimVaultFireGolem` płynnie gaśnie `GlowLight` w ciągu `1.5 s`).

---

## 4. Konfiguracja FireGolem (`AGrimVaultFireGolem`)

| Parametr | Wartość |
|---|---|
| Nazwa / Life | `DisplayName = "Fire Golem"`, `MaxHealth = 100.0f` (4 ciosy gracza po `25` obrażeń) |
| Mesh | `/Game/Characters/FireGolem/SK_FireGolem` (skala `400 / 170 ≈ 2.353`, rotacja `-90°` yaw) |
| Kapsuła | Promień `84 uu`, połowa wysokości `195 uu` |
| Animacje | `A_FireGolem_Idle`, `A_FireGolem_Walking`, `A_FireGolem_Running`, `A_FireGolem_Zombie_Scream`, `A_FireGolem_Dead` |
| Prędkości | `WalkSpeed = 280 uu/s`, `ChaseSpeed = 520 uu/s` |
| Zasięg ataku | `AttackRange = 450.0f` (4.5 m środek–środek pod zionięcie lawą) |
| Światło | `GlowLight`: `45 cd`, kolor `(1.0, 0.35, 0.08)`, promień `380 uu`, gaśnie przez `1.5 s` po śmierci |
| Poziom i XP | `EnemyLevel = 1`, `ExperienceMultiplier = 1.0` → **12 XP** za zabicie bohaterowi na poziomie 1 (wzór i skalowanie: `player_mechanics.md`, „Doświadczenie i awans”). Nagroda przyznawana jest w `AGrimVaultEnemy::Die()`; nowy typ wroga ustawia tylko `EnemyLevel` i `ExperienceMultiplier` |
| Spawn | Po 1 sztuce na każdym markerze `monster_pack` z `.level.json` (7 na mapie `grimvault-01.level.json`) |

---

## 5. Jak dodać nowy typ wroga

1. Utwórz klasę `class AGrimVault<Nazwa> : public AGrimVaultEnemy`.
2. W konstruktorze ustaw:
   - rozmiar kapsuły, mesh i `SetRelativeLocationAndRotation` + `SetRelativeScale3D(FVector(BodyScale))`,
   - `IdleAnim`, `WalkAnim`, `RunAnim`, `AttackAnim`, `DeathAnim`,
   - `WalkSpeed`, `ChaseSpeed` oraz **przeskalowane prędkości klipów**:
     `AnimWalkSpeed = WalkSpeed / BodyScale;` i `AnimRunSpeed = ChaseSpeed / BodyScale;`,
   - parametry w `AIComponent->Config` (np. `AggroRadius`, `LoseAggroRadius`, `AttackRange`, `MaxLeashDistance`).
3. Jeśli wróg ma dodatkowe efekty (światła, Niagara), wygaś je w nadpisanym `OnDied()`.
4. Podepnij klasę w `AGrimVaultGameModeBase` (np. przez `DefaultEnemyClass` lub mapowanie markerów).

---

## 6. Komendy konsoli debugowej

W grze (klawisz `~` / konsola UE) dostępne są komendy zdefiniowane w `AGrimVaultPlayerController`:
- `ToggleEnemyAIDebug` — włącza/wyłącza rysowanie okręgów zasięgów (zielony `AggroRadius`, żółty `LoseAggroRadius`, czerwony `AttackRange`), linii do spawnu (niebieska), ścieżki A* (cyjan) oraz etykiety stanu AI i `LOS`.
- `DamageNearestEnemy <Amount>` — zadaje obrażenia najbliższemu żywemu wrogowi (test prowokacji i śmierci).
- `KillNearestEnemy` — natychmiast zabija najbliższego żywego wroga (test animacji `Dead`).
- `KillAllEnemies` — zabija wszystkich żywych wrogów na poziomie.

## Skupiska i trudność poziomu

- `SpawnEnemies()` stawia na każdym markerze `monster_pack` grupę `PackSizeMin..PackSizeMax` (3–5) wrogów w promieniu `PackRadius` (350 uu), na polach przechodnich, z odstępem `PackMinSpacing`.
- `AGrimVaultEnemy::ApplyDifficulty(HealthScale, DamageScale)` skaluje życie i zadawane obrażenia (vomit i kałuże lawy). Plansza 1: `EnemyHealthScale = 0.5`, `EnemyDamageScale = 0.5` (parametry w `AGrimVaultGameModeBase`).
