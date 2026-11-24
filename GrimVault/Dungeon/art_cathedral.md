# Art Direction — The Cathedral (theme: `cathedral`)

Style bible for the Cathedral level theme of GrimVault (`grimvault-01.level.json`, depth 5).
Use it as the source of truth when generating textures, props, concept art, and 3D model
references with AI tools. Every prompt in section 9 works on its own; you can paste it without
the rest of this document.

---

## 1. Concept & Mood

A gothic cathedral that sank beneath a dying village. It has been desecrated from within.
Something demonic sleeps far below and pushes up through the crypts. Its corruption rises
through cracks in the floor and stains the holy stone. The faithful who stayed became its
servants. Candles still burn, but nobody living lights them.

**Keywords:** gothic, profane, desecrated, oppressive, candle-lit, ancient, blood-stained,
rotting, heretical, claustrophobic, sacred-turned-unholy.

**Tone:** grim dark fantasy. Aim for dread rather than shock. Blood and bodies are present
but understated: dried stains, shrouded corpses, old ritual remains. Avoid fresh, splattery
gore. The player should feel that something old and hungry is watching.

---

## 2. Visual Pillars

1. **Light is scarce and warm; darkness is cold.** Every light source is a small pool of
   amber in a sea of blue-black shadow.
2. **The holy, twisted.** Every religious form (arches, altars, icons, glass) is cracked,
   inverted, defaced, or overgrown with demonic growths and sigils.
3. **Old, worn, handmade.** Nothing is clean or new. There is chipped stone, sagging wood,
   wax buildup, soot, and centuries of grime. Avoid perfect symmetry and pristine surfaces.
4. **Readable from above.** The camera looks down from high up. Silhouettes, floor patterns,
   and light pools must read clearly from that angle.

---

## 3. Colour Palette

| Role | Name | Hex | Use |
|---|---|---|---|
| Base dark | Grave Stone | `#16141A` | Floors, deep shadow areas |
| Base mid | Cathedral Granite | `#2B2830` | Walls, pillars |
| Base light | Weathered Limestone | `#4A4540` | Worn edges, highlights on stone |
| Cold shadow | Crypt Blue | `#1C2230` | Ambient shadow tint, fog |
| Neutral accent | Bone | `#B8A98A` | Skulls, bones, parchment, candle wax |
| Metal | Tarnished Gold | `#7A6230` | Reliquaries, chalices, altar trim |
| Metal | Black Iron | `#26262A` | Gates, chains, cages, hinges |
| Wood | Rotten Oak | `#3A2A1E` | Doors, pews, barrels |
| Warm light | Candle Amber | `#E89A3C` | Candle flames, lit surfaces |
| Accent | Dried Blood | `#5A0E0E` | Stains, cloth, ritual marks |
| Demonic | Hellfire Ember | `#C0300A` | Glowing cracks, sigils, eyes |
| Demonic hot | Sulphur Core | `#FF6A1A` | Hottest point of demonic glow (sparingly) |

**Ratio:** about 80% dark neutrals (stone, iron, shadow), 15% warm light (amber, bone, gold),
and 5% red demonic accents. Red is a warning colour, so save it for corruption, danger,
and points of interest.

**Avoid:** saturated greens, purples, pure white, bright blue, and any pastel tone.

---

## 4. Lighting

- **No daylight or sky light.** The level is underground. The only exceptions are rare, faint
  shafts of cold grey light from broken high windows.
- **Primary sources:** clusters of candles, iron candelabras, wall sconces, and floor braziers.
  These are warm amber (around 2000–2500 K) with a short radius and hard falloff.
- **Demonic sources:** a red-orange glow from floor cracks, sigils, the `stairs_down` pit, and
  shrines. These sources pulse slowly and light surfaces from below.
- **Atmosphere:** low-hanging volumetric haze and drifting dust or ash motes. Smoke gathers
  near the ceiling.
- **Contrast:** deep blacks are allowed and desirable. Large areas stay unlit, and the player's
  light radius reveals them.
- **Shadows:** long, flickering, and dramatic. Pillars and pews cast shadows across the floor.

---

## 5. Materials & Textures

| Material | Description | PBR notes |
|---|---|---|
| Cathedral stone blocks | Large dark granite or limestone ashlar with deep mortar lines, chipped corners, soot streaks, moss in the cracks | Roughness 0.75–0.9, strong normal/height |
| Floor flagstones | Irregular worn slabs, some cracked or sunken; faded engraved tomb slabs and grave inscriptions (unreadable) | Roughness 0.7–0.85; puddles at 0.1–0.2 |
| Desecrated marble | Once-white marble now grey and yellow with stains, defaced carvings, and dark veins that look like infection | Roughness 0.4–0.6 |
| Corrupted stone | Stone split by cracks that glow red from inside, with scorch marks and a charred, bubbled surface | Emissive mask on cracks |
| Rotten oak | Black, waterlogged wood with split grain and iron straps | Roughness 0.8–0.95 |
| Black iron | Hand-forged, pitted, rust bleeding at the joints | Metallic 1.0, roughness 0.6–0.8 |
| Tarnished gold/brass | Dull, darkened, gold showing only on raised edges | Metallic 1.0, roughness 0.35–0.55 |
| Cloth | Torn burgundy and black tapestries, rotting banners, shroud linen | Roughness 0.9+, subsurface optional |
| Wax | Thick layered drips that pool on stone; ivory to yellow | Subsurface, roughness 0.5 |
| Bone | Aged skulls and bones, yellowed and cracked | Roughness 0.6–0.7 |
| Blood / ichor | Dried dark-brown stains; demonic ichor is black with a faint red sheen | Wet variant: roughness 0.15 |

**Texture specs:** seamless and tileable, 2K by default (4K for hero surfaces), and a full PBR
set (albedo, normal, roughness, metallic, AO, height, plus emissive where noted). Albedo must
contain no baked-in lighting.

---

## 6. Camera & Scale

- **Camera:** high isometric ARPG view, pitch about 45–60° looking down, with a fixed or slowly
  rotating yaw.
- **Grid:** one level cell = **200 × 200 Unreal units (2 m × 2 m)**.
- **Walls:** **250 uu high, 40 uu thick**, placed as thin walls on cell edges. The tops of the
  walls are visible from the camera, so model and texture the wall caps (broken crenellations,
  rubble, candles on ledges). Keep the caps dark and cold (Crypt Blue) and the floor warmer and
  lighter: areas the walls close off are filled solid at wall height, and light caps would read
  as raised floor.
- **Floors:** one tile per cell, 2 m square. Floor art must tile without visible seams across
  the grid, so provide 3–4 variations to break up repetition.
- **Props:** design them to snap to the 2 m grid and to keep their silhouettes readable from
  above. Tops matter more than fronts.

---

## 7. Asset List (by template name)

The names match the keys in `mapping.json` and the level-template schema, so each generated
asset maps 1:1 onto its placeholder.

### Tiles

**`floor`**: Worn dark flagstones of mixed sizes. Variants: plain; cracked; engraved tomb
slab; blood-stained; corrupted with a faintly glowing red fissure; wax and candle debris;
scattered bones.

**`wall`**: Gothic stone wall segments, 250 uu tall. Variants: plain ashlar; wall with a
pointed-arch niche holding a defaced saint statue; wall with a torn tapestry; wall with an
iron candle sconce; cracked wall with red light bleeding through; wall with a broken stained-
glass window (dark, cracked, faintly lit). Also needed: a corner piece, a T-junction, and an
end cap with a half-pillar.

**`door`**: A heavy pointed-arch double door in rotten black oak with iron bands and a ring
knocker. A defaced holy symbol is carved above it. Variants: closed; ajar; smashed in with
splinters.

**`stairs_up`**: Narrow worn stone steps leading up into darkness, with a faint cold grey light
above, candle stubs on the steps, and a broken iron railing. This is the way back toward the
surface, so it is the *least* corrupted spot in the level.

**`stairs_down`**: A spiral stair descending into a pit that glows red-orange from below, with
heat haze, scorched edges, and demonic sigils carved around the rim. Chains hang into the
darkness. It is the visual focal point of the level and must read clearly from far away.

**`water`**: Fouled holy water in a sunken baptismal pool or a flooded floor section. The water
is black and still, with a faint red reflection and a scum of ash and wax. Pool rims are
carved stone.

### Markers

**`monster_pack`**: Spawn location for enemy groups; see section 8 for designs. Optional floor
decal: a dried ritual circle or bloody drag marks.

**`chest`**: An ironbound reliquary chest in rotten oak with tarnished gold corners, a heavy
padlock, and candle stubs melted onto the lid. Variant: an ornate stone sarcophagus with a
sliding lid.

**`shrine`**: A small corrupted altar or lectern. Variants: a pale bone-and-candle shrine; a
statue shrine with a weeping (black-ichor) face; a red sigil-stone shrine pulsing with light.
Shrines are mysterious and slightly alluring, so give them more light than their surroundings.

**`barrel`**: An old oak barrel with iron hoops, a stained top, and some barrels cracked open.
Variants: a barrel of tithe grain; a barrel of sacramental wine (dark red stain); an explosive
barrel with a faint ember glow and sulphur crust.

**`boss`**: The demonic champion of this floor; see section 8. Its arena dressing includes a
large inverted altar, a ring of black candles, and a floor sigil glowing ember red.

**`player_start`**: A small pool of safe light: a lit candelabra beside a fallen pilgrim's pack
and an unbroken (still holy) icon. It is the warmest, most "human" spot in the level.

### Prefabs (cathedral theme)

**`shrine-alcove`**: A small chapel recess with a shrine on a raised step, flanked by two
candelabras, with tattered banners and a vaulted ceiling fragment overhead.

**`barrel-cellar`**: A storage crypt with stacked barrels and crates, cobwebs, rat-gnawed
sacks, a low vaulted ceiling, and a single hanging lantern.

### Set dressing (scatter props)

Broken pews (some overturned); cracked altars; iron candelabras (standing and fallen); candle
clusters on the floor; hanging gibbet cages; chains and meat hooks; corpses under bloodied
shrouds; piles of skulls; inverted holy symbols; demonic sigils painted in dried blood; rubble
piles; collapsed pillars; censers; lecterns with rotting tomes; burial niches with skeletons;
fallen statues of praying figures with defaced faces.

---

## 8. Creatures & Enemies

All designs are original and should follow these rules:

- **Theme:** the cathedral's congregation and clergy, consumed by the thing below. Fallen
  monks and priests in rotting robes, skeletal acolytes, emaciated flagellants, and small
  imp-like demons that have crawled up from the depths.
- **Silhouette:** gaunt, hunched, elongated limbs. Robes and hoods create strong, readable
  shapes from above.
- **Colour:** robes in black, dried-blood red, and dirty bone-white. Skin is grey and
  corpse-pale. Demonic parts (horns, claws, eyes, wounds) glow ember red. No bright colours.
- **Boss (depth 5):** a corrupted high priest fused with a demon, larger than everything else.
  He wears a cracked gold mitre that has grown horns, a vestment of flayed banners, and a
  ribcage that glows red, and he carries a censer that spills embers. Fragments of his holiness
  remain (the gold, the robes), being eaten from within by the demonic.

---

## 9. Prompt Kit

### Base positive prompt (prepend to everything)

```
dark gothic fantasy, desecrated underground cathedral corrupted by demonic presence,
grim and oppressive atmosphere, ancient worn stone, candlelight in deep darkness,
cold blue-black shadows, warm amber candle glow, subtle ember-red demonic glow,
dried blood stains, soot and grime, hand-crafted medieval detail, painterly realism,
muted desaturated palette, high contrast, volumetric haze
```

### Negative prompt

```
bright colors, saturated, pastel, cartoon, anime, chibi, cute, clean, pristine, new,
modern objects, sci-fi, neon, daylight, sunlight, blue sky, green foliage, plastic,
text, letters, watermark, signature, logo, UI, frame, border, blurry, low detail,
excessive gore, fresh splatter
```

### Per-target suffixes

**Seamless texture:**
```
seamless tileable texture, top-down orthographic flat view, even neutral lighting,
no shadows, no perspective, PBR albedo, 2048x2048
```

**Isometric prop / sprite reference:**
```
single game prop, isometric view from above at 50 degrees, centered, isolated on
plain dark grey background, full object visible, clear silhouette, game asset
```

**Environment concept art:**
```
environment concept art, high isometric ARPG camera, wide shot of a cathedral
dungeon room, readable floor layout, pools of candlelight, cinematic
```

**3D model reference / turnaround:**
```
3D model reference sheet, orthographic front side back and top views, neutral
lighting, plain background, game-ready low-poly to mid-poly prop
```

### Ready-to-paste examples

**Floor texture**
```
dark gothic fantasy, desecrated underground cathedral, worn dark granite flagstones
of irregular sizes, deep mortar gaps, cracks, faint dried blood stains, wax drips,
soot, seamless tileable texture, top-down orthographic flat view, even neutral
lighting, no shadows, PBR albedo, muted desaturated palette, 2048x2048
Negative: bright colors, cartoon, clean, modern, text, watermark, perspective
```

**Corrupted floor variant**
```
dark gothic fantasy, cathedral stone floor slabs split by deep cracks glowing
ember red from below, scorched charred edges, ash, seamless tileable texture,
top-down orthographic flat view, emissive cracks, muted palette, 2048x2048
Negative: bright colors, cartoon, clean, modern, text, watermark
```

**Wall segment**
```
dark gothic fantasy, section of ancient cathedral wall, dark limestone ashlar blocks,
pointed gothic arch niche with defaced saint statue, iron candle sconce with melted
candles, soot streaks, torn burgundy tapestry, game asset, front orthographic view,
plain dark background
Negative: bright colors, cartoon, clean, modern, text, watermark, sunlight
```

**Stairs down (focal point)**
```
dark gothic fantasy, spiral stone staircase descending into a pit glowing red-orange
from below, heat haze, scorched rim carved with demonic sigils, rusted chains hanging
into darkness, candles at the edge, isometric view from above at 50 degrees, game
asset, ominous
Negative: bright colors, cartoon, daylight, text, watermark
```

**Shrine**
```
dark gothic fantasy, small corrupted stone shrine, weeping statue with black ichor
tears, ring of burning candles, bone offerings, faint red sigil glow, single game
prop, isometric view from above at 50 degrees, isolated on plain dark grey background
Negative: bright colors, cartoon, clean, text, watermark
```

**Chest**
```
dark gothic fantasy, ironbound reliquary chest of rotten black oak, tarnished gold
corners, heavy iron padlock, melted candle stubs on the lid, single game prop,
isometric view from above at 50 degrees, isolated on plain dark grey background
Negative: bright colors, cartoon, pirate, clean, text, watermark
```

**Monster (fallen acolyte)**
```
dark gothic fantasy creature design, gaunt fallen monk in rotting black and
dried-blood robes, hood, corpse-grey skin, elongated clawed hands, glowing ember-red
eyes, hunched silhouette, full body, isometric view from above, plain dark background,
character concept art
Negative: bright colors, cartoon, cute, anime, armor shine, text, watermark
```

**Boss (corrupted high priest)**
```
dark gothic fantasy boss design, towering corrupted high priest fused with a demon,
cracked gold mitre sprouting horns, vestments of flayed banners, ribcage glowing
ember red, swinging a censer spilling embers, gaunt and terrifying, full body,
character concept art, plain dark background
Negative: bright colors, cartoon, cute, anime, text, watermark, excessive gore
```

**Environment concept**
```
dark gothic fantasy, desecrated underground cathedral nave, broken pews, collapsed
pillars, candle clusters on the floor, red glowing cracks, hanging gibbet cages,
haze, high isometric ARPG camera, environment concept art, cinematic, muted palette
Negative: bright colors, daylight, cartoon, modern, text, watermark
```

---

## 10. Consistency Rules

### Do
- Keep every image mostly dark. If an image looks "nice and bright", it is wrong.
- Use warm amber for safety and life, and red-orange for demons and danger.
- Show age everywhere: wear, cracks, wax, soot, and dust.
- Twist religious imagery rather than removing it.
- Check that the asset still reads clearly when viewed from high above at small size.

### Don't
- Use clean marble, white light, or polished gold.
- Add modern, sci-fi, or industrial elements.
- Use readable text or real-world religious scripture or symbols. Use invented sigils and
  unreadable glyphs.
- Let red dominate a scene. It is an accent, not a base colour.
- Copy the look, characters, or assets of existing games. Every design must be original.

### Depth progression
The cathedral becomes more corrupted with depth. Use these tiers:

| Depth | Corruption |
|---|---|
| 1–2 | Mostly intact, abandoned, dusty; red only in rare cracks |
| 3–4 | Desecration is visible: blood rituals, broken icons, more glowing cracks |
| **5 (this level)** | **Mid-corruption: frequent red fissures, demonic growths on pillars, sigils on walls, half the candles black** |
| 6+ | Stone visibly melting into flesh and ember; holy forms barely recognisable |
