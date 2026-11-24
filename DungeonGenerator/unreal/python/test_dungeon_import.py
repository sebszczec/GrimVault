"""Unit tests for the engine-free part of the importer. Run with:

    python -m unittest discover -s unreal/python -p "test_*.py"
"""

import unittest

from dungeon_import import CELL_SIZE, MeshEntry, load_mapping, plan_enclosed_fill, plan_placements, plan_thin_wall, player_start

MAPPING = {
    "floor": "/Game/Dungeon/SM_Floor.SM_Floor",
    "wall": "/Game/Dungeon/SM_Wall.SM_Wall",
    "chest": "/Game/Dungeon/SM_Chest.SM_Chest",
}

LEVEL = {
    "width": 3,
    "height": 2,
    # row 0: wall floor void / row 1: floor floor wall
    "tiles": ["wall", "floor", "void", "floor", "floor", "wall"],
    "markers": [
        {"kind": "chest", "x": 1, "y": 1},
        {"kind": "player_start", "x": 0, "y": 1},
        {"kind": "boss", "x": 2, "y": 0},  # not in mapping, so skipped
    ],
}


class PlanPlacementsTest(unittest.TestCase):
    def test_places_mapped_tiles_and_skips_void(self):
        placements = plan_placements(LEVEL, load_mapping(MAPPING))
        tiles = [(p.kind, p.x, p.y) for p in placements if p.kind != "chest"]
        self.assertEqual(
            tiles,
            [
                ("wall", 0.0, 0.0),
                ("floor", CELL_SIZE, 0.0),
                ("floor", 0.0, CELL_SIZE),
                ("floor", CELL_SIZE, CELL_SIZE),
                ("wall", 2 * CELL_SIZE, CELL_SIZE),
            ],
        )

    def test_markers_are_centred_in_their_cell(self):
        chest = next(p for p in plan_placements(LEVEL, load_mapping(MAPPING)) if p.kind == "chest")
        self.assertEqual((chest.x, chest.y), (1.5 * CELL_SIZE, 1.5 * CELL_SIZE))
        self.assertEqual(chest.mesh, MAPPING["chest"])

    def test_unmapped_names_are_skipped_not_errors(self):
        kinds = {p.kind for p in plan_placements(LEVEL, load_mapping({"floor": MAPPING["floor"]}))}
        self.assertEqual(kinds, {"floor"})

    def test_player_start_is_not_a_mesh(self):
        kinds = {p.kind for p in plan_placements(LEVEL, load_mapping(MAPPING))}
        self.assertNotIn("player_start", kinds)

    def test_player_start_position(self):
        self.assertEqual(player_start(LEVEL), (0.5 * CELL_SIZE, 1.5 * CELL_SIZE))

    def test_no_player_start_returns_none(self):
        self.assertIsNone(player_start({**LEVEL, "markers": []}))


class LoadMappingTest(unittest.TestCase):
    def test_accepts_asset_paths(self):
        self.assertEqual(load_mapping(MAPPING), {name: MeshEntry(path) for name, path in MAPPING.items()})

    def test_rejects_non_asset_values(self):
        with self.assertRaises(ValueError):
            load_mapping({"wall": "SM_Wall"})
        with self.assertRaises(ValueError):
            load_mapping({"wall": 3})

    def test_accepts_objects_with_defaults(self):
        mapping = load_mapping({"wall": {"mesh": "/Engine/BasicShapes/Cube.Cube"}})
        self.assertEqual(mapping["wall"], MeshEntry("/Engine/BasicShapes/Cube.Cube"))

    def test_reads_scale_offset_material_and_color(self):
        material = "/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"
        mapping = load_mapping(
            {
                "wall": {
                    "mesh": "/Engine/BasicShapes/Cube.Cube",
                    "scale": [2, 2, 3],
                    "offset": [100, 100, 150],
                    "material": material,
                    "color": [0.5, 0.25, 0],
                }
            }
        )
        self.assertEqual(
            mapping["wall"],
            MeshEntry("/Engine/BasicShapes/Cube.Cube", (2.0, 2.0, 3.0), (100.0, 100.0, 150.0), material, (0.5, 0.25, 0.0)),
        )
        wall = next(p for p in plan_placements(LEVEL, mapping) if p.kind == "wall")
        self.assertEqual(wall.material, material)

    def test_rejects_bad_objects(self):
        with self.assertRaises(ValueError):
            load_mapping({"wall": {"scale": [1, 1, 1]}})  # no mesh
        with self.assertRaises(ValueError):
            load_mapping({"wall": {"mesh": "/Engine/BasicShapes/Cube.Cube", "scale": [1, 1]}})
        with self.assertRaises(ValueError):
            load_mapping({"wall": {"mesh": "/Engine/BasicShapes/Cube.Cube", "offset": [0, "a", 0]}})
        with self.assertRaises(ValueError):
            load_mapping({"wall": {"mesh": "/Engine/BasicShapes/Cube.Cube", "material": "BasicShapeMaterial"}})


class OffsetPlacementTest(unittest.TestCase):
    def test_offset_and_scale_are_applied_after_cell_maths(self):
        mapping = load_mapping(
            {
                "wall": {"mesh": "/Engine/BasicShapes/Cube.Cube", "scale": [2, 2, 3], "offset": [100, 100, 150]},
                "chest": {"mesh": "/Engine/BasicShapes/Cube.Cube", "offset": [0, 0, 25]},
            }
        )
        placements = plan_placements(LEVEL, mapping)
        wall = next(p for p in placements if p.kind == "wall")
        self.assertEqual((wall.x, wall.y, wall.z, wall.scale), (100.0, 100.0, 150.0, (2.0, 2.0, 3.0)))
        chest = next(p for p in placements if p.kind == "chest")
        self.assertEqual((chest.x, chest.y, chest.z), (1.5 * CELL_SIZE, 1.5 * CELL_SIZE, 25.0))


CUBE = "/Engine/BasicShapes/Cube.Cube"
THIN_MAPPING = {
    "floor": {"mesh": CUBE, "scale": [2, 2, 0.1], "offset": [100, 100, -5]},
    "wall": {"mesh": CUBE, "thin": {"thickness": 40, "height": 250, "fill": "floor"}},
}


def thin_level(rows: list[str]) -> dict:
    """A level from ASCII rows: '#' wall, '*' torch, '.' floor, '+' door, ' ' void."""
    names = {"#": "wall", "*": "torch", ".": "floor", "+": "door", " ": "void"}
    return {
        "width": len(rows[0]),
        "height": len(rows),
        "tiles": [names[c] for row in rows for c in row],
        "markers": [],
    }


class ThinWallTest(unittest.TestCase):
    def pieces(self, rows: list[str], x: int, y: int):
        mapping = load_mapping(THIN_MAPPING)
        return plan_thin_wall(thin_level(rows), x, y, mapping["wall"], mapping)

    def test_isolated_wall_is_a_post(self):
        pieces = self.pieces([" ", "#", " "], 0, 1)  # neighbours are void
        self.assertEqual(len(pieces), 1)
        post = pieces[0]
        self.assertEqual((post.x, post.y, post.z), (100.0, 300.0, 125.0))
        self.assertEqual(post.size, (40.0, 40.0, 250.0))

    def test_arms_reach_the_edges_toward_wall_neighbours_only(self):
        # Wall in the middle of a horizontal run, with a door above and floor below.
        walls = [p for p in self.pieces([" + ", "###", " . "], 1, 1) if p.kind == "wall"]
        arms = sorted((p.x, p.y, p.size) for p in walls[1:])
        self.assertEqual(arms, [(250.0, 300.0, (100.0, 40.0, 250.0)), (350.0, 300.0, (100.0, 40.0, 250.0))])
        # Each arm ends exactly on the cell edge (x = 200 and x = 400).
        self.assertEqual([x - 50 for x, _, _ in arms][0], 200.0)
        self.assertEqual([x + 50 for x, _, _ in arms][1], 400.0)

    def test_fill_covers_only_quarters_touching_walkable_tiles(self):
        # Outer wall with floor below it: only the two lower quarters get floor.
        fills = [p for p in self.pieces(["   ", "###", "..."], 1, 1) if p.kind == "floor"]
        self.assertEqual(sorted((p.x, p.y) for p in fills), [(250.0, 350.0), (350.0, 350.0)])
        self.assertEqual(fills[0].scale, (1.0, 1.0, 0.1))
        self.assertEqual(fills[0].z, -5.0)

    def test_diagonal_walkable_tile_fills_its_corner(self):
        fills = [p for p in self.pieces(["  .", " # ", "   "], 1, 1) if p.kind == "floor"]
        self.assertEqual([(p.x, p.y) for p in fills], [(350.0, 250.0)])

    def test_plan_placements_uses_thin_walls(self):
        level = thin_level(["###", "#.#", "###"])
        placements = plan_placements(level, load_mapping(THIN_MAPPING))
        posts = [p for p in placements if p.kind == "wall" and p.size == (40.0, 40.0, 250.0)]
        self.assertEqual(len(posts), 8)
        self.assertTrue(all(p.kind != "wall" or p.size is not None for p in placements))

    def test_rejects_bad_thin(self):
        with self.assertRaises(ValueError):
            load_mapping({"wall": {"mesh": CUBE, "thin": {"thickness": 0, "height": 250}}})
        with self.assertRaises(ValueError):
            load_mapping({"wall": {"mesh": CUBE, "thin": {"thickness": 40}}})
        with self.assertRaises(ValueError):
            load_mapping({"wall": {"mesh": CUBE, "thin": {"thickness": 40, "height": 250, "fill": "floor"}}})
        with self.assertRaises(ValueError):
            load_mapping({"wall": {"mesh": CUBE, "thin": {"thickness": 40, "height": 250, "solid": "yes"}}})


SOLID_MAPPING = {
    "floor": THIN_MAPPING["floor"],
    "wall": {"mesh": CUBE, "thin": {"thickness": 40, "height": 250, "fill": "floor", "solid": True}},
}


class EnclosedFillTest(unittest.TestCase):
    def quarters(self, rows: list[str], mapping: dict = SOLID_MAPPING):
        return sorted((p.x, p.y) for p in plan_enclosed_fill(thin_level(rows), load_mapping(mapping)))

    def test_void_inside_a_wall_ring_is_filled(self):
        rows = ["     ", " ### ", " # # ", " ### ", "     "]
        filled = self.quarters(rows)
        self.assertEqual(len(filled), 4 + 4 * 2 + 4 * 1)  # void cell, inner halves of sides, inner corners
        self.assertIn((450.0, 450.0), filled)
        self.assertIn((550.0, 550.0), filled)
        self.assertNotIn((250.0, 250.0), filled)  # outer quarter of a corner stays empty

    def test_block_between_corridors_is_filled_and_sized(self):
        rows = ["#####", "#...#", "#####", "#####", "#...#", "#####"]
        pieces = plan_enclosed_fill(thin_level(rows), load_mapping(SOLID_MAPPING))
        # Rows 2 and 3 face each other: row 2's lower half and row 3's upper half, between the
        # centre lines of the outer columns (inner half of x = 0 to inner half of x = 4).
        self.assertEqual(sorted({p.y for p in pieces}), [550.0, 650.0])
        self.assertEqual(min(p.x for p in pieces), 150.0)
        self.assertEqual(max(p.x for p in pieces), 850.0)
        self.assertEqual((pieces[0].kind, pieces[0].z, pieces[0].size), ("wall", 125.0, (100.0, 100.0, 250.0)))

    def test_open_room_and_outer_void_are_not_filled(self):
        self.assertEqual(self.quarters(["     ", " ### ", " #.# ", " ### ", "     "]), [])

    def test_needs_solid(self):
        self.assertEqual(self.quarters([" ### ", " # # ", " ### "], THIN_MAPPING), [])

    def test_plan_placements_includes_fill(self):
        level = thin_level(["#####", "#   #", "#####"])
        sizes = [p.size for p in plan_placements(level, load_mapping(SOLID_MAPPING))]
        self.assertIn((100.0, 100.0, 250.0), sizes)


class AliasTest(unittest.TestCase):
    MAPPING = {**SOLID_MAPPING, "torch": {"as": "wall", "actor": "/Script/GrimVault.GrimVaultTorch"}}

    def test_torch_is_built_like_a_wall(self):
        mapping = load_mapping(self.MAPPING)
        rows = ["#####", "#...#", "##*##", "#   #", "#####"]
        torch = plan_placements(thin_level(rows), mapping)
        wall = plan_placements(thin_level([r.replace("*", "#") for r in rows]), mapping)
        self.assertEqual(torch, wall)

    def test_as_must_name_an_entry_without_as(self):
        with self.assertRaises(ValueError):
            load_mapping({"torch": {"as": "wall"}})
        with self.assertRaises(ValueError):
            load_mapping({**SOLID_MAPPING, "torch": {"as": "wall"}, "lamp": {"as": "torch"}})
        with self.assertRaises(ValueError):
            load_mapping({**SOLID_MAPPING, "torch": {"as": 3}})


if __name__ == "__main__":
    unittest.main()
