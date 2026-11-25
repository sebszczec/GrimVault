"""Import a level template (.level.json) into the open Unreal Editor level.

Run from the editor's Python console or the Output Log's Python mode:

    import sys
    sys.path.append(r"C:/.../DungeonGenerator/unreal/python")
    import dungeon_import
    dungeon_import.import_level(
        r"C:/.../DungeonGenerator/levels/crypt.level.json",
        r"C:/.../DungeonGenerator/unreal/mapping.example.json",
    )

The planning functions below have no engine dependency and are unit-tested in
test_dungeon_import.py. Only import_level() touches the `unreal` module, which
exists only inside the editor.
"""

from __future__ import annotations

import json
from dataclasses import dataclass

# Unreal units per tile. 200 = 2 m, the usual Unreal grid size.
CELL_SIZE = 200.0


Vec3 = tuple[float, float, float]

# Tiles a player can stand on; matches the validator in packages/core.
WALKABLE_TILES = frozenset({"floor", "door", "stairs_up", "stairs_down"})


@dataclass(frozen=True)
class ThinWall:
    """Draws a tile as a thin wall on the cell's centre lines instead of one mesh per cell."""

    thickness: float
    height: float
    fill: str | None = None  # mapping name placed on the parts of the cell next to walkable tiles
    solid: bool = False  # also fill areas the walls close off from the map edge and walkable tiles


@dataclass(frozen=True)
class MeshEntry:
    """One mapping value. `offset` is in Unreal units and added to the cell point."""

    mesh: str  # asset path, e.g. "/Game/Dungeon/Meshes/SM_Wall.SM_Wall"
    scale: Vec3 = (1.0, 1.0, 1.0)
    offset: Vec3 = (0.0, 0.0, 0.0)
    material: str | None = None  # replaces the mesh's first material
    color: Vec3 | None = None  # linear RGB; applied by the C++ loader only
    thin: ThinWall | None = None
    # "as": the tile is built as this other mapping name (e.g. a torch as a wall); `mesh` is then unused.
    as_tile: str | None = None


@dataclass(frozen=True)
class Placement:
    kind: str  # tile or marker name, e.g. "wall" or "chest"
    x: float
    y: float
    mesh: str  # asset path, e.g. "/Game/Dungeon/Meshes/SM_Wall.SM_Wall"
    scale: Vec3 = (1.0, 1.0, 1.0)
    z: float = 0.0
    material: str | None = None
    # When set, (x, y, z) is the centre of a box of this size in Unreal units, and the mesh is
    # scaled to fill it from its bounds; `scale` is then unused.
    size: Vec3 | None = None


def _vec3(name: str, field: str, value, default: Vec3 | None) -> Vec3 | None:
    if value is None:
        return default
    if (
        not isinstance(value, list)
        or len(value) != 3
        or not all(isinstance(v, (int, float)) and not isinstance(v, bool) for v in value)
    ):
        raise ValueError(f'mapping "{name}" field "{field}" must be three numbers, got {value!r}')
    return (float(value[0]), float(value[1]), float(value[2]))


def load_mapping(data: dict) -> dict[str, MeshEntry]:
    """Checks the mapping. A value is an asset path string, or an object with "mesh" and
    optional "scale", "offset", "color" ([x, y, z] each), "material" (asset path) and
    "thin" ({"thickness", "height", "fill"?, "solid"?}; scale and offset are then not used for that tile).
    An object with "as" (another mapping name) instead of "mesh" builds the tile as that name.
    "actor" (a class spawned per tile) and "decal" (a floor decal under a marker) are used only by
    the C++ loader and are ignored here; an entry with only a "decal" is left out."""
    mapping: dict[str, MeshEntry] = {}
    for name, value in data.items():
        if isinstance(value, dict) and "decal" in value and "mesh" not in value and "as" not in value:
            continue
        if isinstance(value, dict) and "as" in value:
            target = value["as"]
            if not isinstance(target, str):
                raise ValueError(f'mapping "{name}" field "as" must be a mapping name, got {target!r}')
            mapping[name] = MeshEntry("", as_tile=target)
            continue
        if isinstance(value, dict):
            path = value.get("mesh")
            extras = value
        else:
            path = value
            extras = {}
        if not isinstance(path, str) or not path.startswith("/"):
            raise ValueError(f'mapping "{name}" must be an asset path starting with "/", got {path!r}')
        material = extras.get("material")
        if material is not None and (not isinstance(material, str) or not material.startswith("/")):
            raise ValueError(f'mapping "{name}" field "material" must be an asset path starting with "/", got {material!r}')
        mapping[name] = MeshEntry(
            path,
            _vec3(name, "scale", extras.get("scale"), (1.0, 1.0, 1.0)),
            _vec3(name, "offset", extras.get("offset"), (0.0, 0.0, 0.0)),
            material,
            _vec3(name, "color", extras.get("color"), None),
            _thin(name, extras.get("thin")),
        )
    for name, entry in mapping.items():
        if entry.thin is not None and entry.thin.fill is not None and entry.thin.fill not in mapping:
            raise ValueError(f'mapping "{name}" thin "fill" names "{entry.thin.fill}", which is not in the mapping')
        if entry.as_tile is not None:
            target = mapping.get(entry.as_tile)
            if target is None or target.as_tile is not None:
                raise ValueError(f'mapping "{name}" "as" names "{entry.as_tile}", which must be a mapping entry without "as"')
    return mapping


def resolve_aliases(level: dict, mapping: dict[str, MeshEntry]) -> dict:
    """The level with every tile whose entry has "as" renamed to that entry, so a torch cell
    is built, and joins its neighbours, exactly like a wall."""
    tiles = [mapping[t].as_tile if t in mapping and mapping[t].as_tile is not None else t for t in level["tiles"]]
    return {**level, "tiles": tiles}


def _thin(name: str, value) -> ThinWall | None:
    if value is None:
        return None
    if not isinstance(value, dict):
        raise ValueError(f'mapping "{name}" field "thin" must be an object, got {value!r}')
    numbers = {}
    for field in ("thickness", "height"):
        number = value.get(field)
        if not isinstance(number, (int, float)) or isinstance(number, bool) or number <= 0:
            raise ValueError(f'mapping "{name}" thin "{field}" must be a positive number, got {number!r}')
        numbers[field] = float(number)
    fill = value.get("fill")
    if fill is not None and not isinstance(fill, str):
        raise ValueError(f'mapping "{name}" thin "fill" must be a mapping name, got {fill!r}')
    solid = value.get("solid", False)
    if not isinstance(solid, bool):
        raise ValueError(f'mapping "{name}" thin "solid" must be true or false, got {solid!r}')
    return ThinWall(numbers["thickness"], numbers["height"], fill, solid)


def plan_thin_wall(
    level: dict, x: int, y: int, entry: MeshEntry, mapping: dict[str, MeshEntry], cell_size: float = CELL_SIZE
) -> list[Placement]:
    """Pieces for one thin-wall cell: a post at the centre, an arm toward each orthogonal
    neighbour with the same tile, and the fill entry on each quarter of the cell that touches
    a walkable tile (through its two orthogonal neighbours or its diagonal one)."""
    assert entry.thin is not None
    width, height = level["width"], level["height"]
    tiles = level["tiles"]

    def tile_at(cx: int, cy: int) -> str:
        return tiles[cy * width + cx] if 0 <= cx < width and 0 <= cy < height else "void"

    kind = tile_at(x, y)
    thin = entry.thin
    half = cell_size / 2
    cx, cy, cz = (x + 0.5) * cell_size, (y + 0.5) * cell_size, thin.height / 2
    pieces = [Placement(kind, cx, cy, entry.mesh, z=cz, material=entry.material, size=(thin.thickness, thin.thickness, thin.height))]

    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        if tile_at(x + dx, y + dy) != kind:
            continue
        # From the centre to the shared edge; the neighbour's arm continues from there.
        size = (half, thin.thickness, thin.height) if dx else (thin.thickness, half, thin.height)
        pieces.append(
            Placement(kind, cx + dx * half / 2, cy + dy * half / 2, entry.mesh, z=cz, material=entry.material, size=size)
        )

    fill = mapping.get(thin.fill) if thin.fill is not None else None
    if fill is not None:
        sx, sy, sz = fill.scale
        ox, oy, oz = fill.offset
        for qx in (0, 1):
            for qy in (0, 1):
                sx_dir, sy_dir = (1 if qx else -1), (1 if qy else -1)
                touching = (tile_at(x + sx_dir, y), tile_at(x, y + sy_dir), tile_at(x + sx_dir, y + sy_dir))
                if not any(t in WALKABLE_TILES for t in touching):
                    continue
                # The fill entry's own cell placement, shrunk to this quarter.
                pieces.append(
                    Placement(
                        thin.fill,
                        x * cell_size + qx * half + ox / 2,
                        y * cell_size + qy * half + oy / 2,
                        fill.mesh,
                        (sx / 2, sy / 2, sz),
                        oz,
                        fill.material,
                    )
                )
    return pieces


def plan_enclosed_fill(level: dict, mapping: dict[str, MeshEntry], cell_size: float = CELL_SIZE) -> list[Placement]:
    """Full-height blocks on the quarter cells that thin walls close off: those not reachable from
    the map edge or a walkable tile without crossing a wall arm. Only for "solid" thin entries.

    A quarter of a thin-wall cell uses that cell's entry (none unless it is solid); any other
    quarter uses the first solid entry by name."""
    solid = sorted(name for name, entry in mapping.items() if entry.thin is not None and entry.thin.solid)
    if not solid:
        return []
    width, height = level["width"], level["height"]
    tiles = level["tiles"]
    half = cell_size / 2

    def tile_at(cx: int, cy: int) -> str:
        return tiles[cy * width + cx] if 0 <= cx < width and 0 <= cy < height else "void"

    def thin_at(cx: int, cy: int) -> MeshEntry | None:
        entry = mapping.get(tile_at(cx, cy))
        return entry if entry is not None and entry.thin is not None else None

    def arm(cx: int, cy: int, dx: int, dy: int) -> bool:
        return thin_at(cx, cy) is not None and tile_at(cx + dx, cy + dy) == tile_at(cx, cy)

    def is_open(qx: int, qy: int) -> bool:
        cx, cy = qx // 2, qy // 2
        sx, sy = (1 if qx % 2 else -1), (1 if qy % 2 else -1)
        return any(t in WALKABLE_TILES for t in (tile_at(cx, cy), tile_at(cx + sx, cy), tile_at(cx, cy + sy), tile_at(cx + sx, cy + sy)))

    qw, qh = width * 2, height * 2
    reached = [[False] * qw for _ in range(qh)]
    stack = []
    for qy in range(qh):
        for qx in range(qw):
            if qx in (0, qw - 1) or qy in (0, qh - 1) or is_open(qx, qy):
                reached[qy][qx] = True
                stack.append((qx, qy))
    while stack:
        qx, qy = stack.pop()
        for nx, ny in ((qx + 1, qy), (qx - 1, qy), (qx, qy + 1), (qx, qy - 1)):
            if not (0 <= nx < qw and 0 <= ny < qh) or reached[ny][nx]:
                continue
            # Inside one cell, the arm running between the two quarters blocks the way.
            if nx // 2 == qx // 2 and ny == qy and arm(qx // 2, qy // 2, 0, 1 if qy % 2 else -1):
                continue
            if ny // 2 == qy // 2 and nx == qx and arm(qx // 2, qy // 2, 1 if qx % 2 else -1, 0):
                continue
            reached[ny][nx] = True
            stack.append((nx, ny))

    pieces = []
    for qy in range(qh):
        for qx in range(qw):
            if reached[qy][qx]:
                continue
            cx, cy = qx // 2, qy // 2
            own = thin_at(cx, cy)
            if own is not None and not own.thin.solid:
                continue
            kind = tile_at(cx, cy) if own is not None else solid[0]
            entry = mapping[kind]
            pieces.append(
                Placement(
                    kind,
                    cx * cell_size + (qx % 2 + 0.5) * half,
                    cy * cell_size + (qy % 2 + 0.5) * half,
                    entry.mesh,
                    z=entry.thin.height / 2,
                    material=entry.material,
                    size=(half, half, entry.thin.height),
                )
            )
    return pieces


def _place(kind: str, x: float, y: float, entry: MeshEntry) -> Placement:
    dx, dy, dz = entry.offset
    return Placement(kind, x + dx, y + dy, entry.mesh, entry.scale, dz, entry.material)


def plan_placements(level: dict, mapping: dict[str, MeshEntry], cell_size: float = CELL_SIZE) -> list[Placement]:
    """Turns a level template into mesh placements. Unmapped names are skipped, not errors."""
    level = resolve_aliases(level, mapping)
    width = level["width"]
    placements: list[Placement] = []

    for index, tile in enumerate(level["tiles"]):
        entry = mapping.get(tile)
        if tile == "void" or entry is None:
            continue
        if entry.thin is not None:
            placements.extend(plan_thin_wall(level, index % width, index // width, entry, mapping, cell_size))
            continue
        placements.append(_place(tile, (index % width) * cell_size, (index // width) * cell_size, entry))
    placements.extend(plan_enclosed_fill(level, mapping, cell_size))

    for marker in level["markers"]:
        if marker["kind"] == "player_start":
            continue  # handled by player_start(), which spawns a PlayerStart actor
        entry = mapping.get(marker["kind"])
        if entry is None:
            continue
        placements.append(
            _place(
                marker["kind"],
                (marker["x"] + 0.5) * cell_size,
                (marker["y"] + 0.5) * cell_size,
                entry,
            )
        )
    return placements


def player_start(level: dict, cell_size: float = CELL_SIZE) -> tuple[float, float] | None:
    for marker in level["markers"]:
        if marker["kind"] == "player_start":
            return ((marker["x"] + 0.5) * cell_size, (marker["y"] + 0.5) * cell_size)
    return None


def import_level(level_path: str, mapping_path: str, cell_size: float = CELL_SIZE) -> int:
    """Spawns the level into the open editor map. Returns how many actors were spawned.

    Requires the Unreal Editor's Python environment. Not run by the unit tests.
    Mapping scale, offset and material are applied; "color" is applied only by the C++ loader.
    """
    import unreal  # only available inside the editor

    with open(level_path, encoding="utf-8") as f:
        level = json.load(f)
    with open(mapping_path, encoding="utf-8") as f:
        mapping = load_mapping(json.load(f))

    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    meshes: dict[str, unreal.StaticMesh] = {}
    spawned = 0

    for p in plan_placements(level, mapping, cell_size):
        if p.mesh not in meshes:
            mesh = unreal.EditorAssetLibrary.load_asset(p.mesh)
            if mesh is None:
                raise RuntimeError(f"mesh not found: {p.mesh} (mapped from {p.kind})")
            meshes[p.mesh] = mesh
        location, scale = (p.x, p.y, p.z), p.scale
        if p.size is not None:
            # Fit the mesh's bounds to the box, as the C++ loader does.
            bounds = meshes[p.mesh].get_bounds()
            extent, origin = bounds.box_extent, bounds.origin
            scale = (p.size[0] / (2 * extent.x), p.size[1] / (2 * extent.y), p.size[2] / (2 * extent.z))
            location = (p.x - origin.x * scale[0], p.y - origin.y * scale[1], p.z - origin.z * scale[2])
        actor = subsystem.spawn_actor_from_class(
            unreal.StaticMeshActor, unreal.Vector(*location), unreal.Rotator(), False
        )
        actor.static_mesh_component.set_static_mesh(meshes[p.mesh])
        actor.set_actor_scale3d(unreal.Vector(*scale))
        if p.material is not None:
            material = unreal.EditorAssetLibrary.load_asset(p.material)
            if material is None:
                raise RuntimeError(f"material not found: {p.material} (mapped from {p.kind})")
            actor.static_mesh_component.set_material(0, material)
        actor.set_actor_label(f"{p.kind}_{int(p.x // cell_size)}_{int(p.y // cell_size)}")
        spawned += 1

    start = player_start(level, cell_size)
    if start is not None:
        subsystem.spawn_actor_from_class(
            unreal.PlayerStart, unreal.Vector(start[0], start[1], 100.0), unreal.Rotator(), False
        )
        spawned += 1

    return spawned
