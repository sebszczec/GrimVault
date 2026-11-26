"""Build the electric attack effect of a sword in /Game/Characters/Weapons/FX and hook it into its data asset.

Run headless (editor closed) through the pythonscript commandlet, like ue_build_fire.py. Needs the
GrimVault module built, for unreal.GrimVaultEditorTools and UGrimVaultWeaponData::AttackEffects.

AGrimVaultCharacter plays the weapon's AttackEffects at the centre of the sword mesh's bounds for as long as a
swing lasts, and fades a point light (AttackLightColor, AttackLightIntensity) in and out with them:
- NS_SwordLightning: short-lived additive arcs (~0.05-0.11 s) crackling around the blade, each a random cell of
  the arc sheet turned at random, so a few overlapping ones read as lightning running along the steel.
- NS_SwordSparks: tiny blue-white sparks thrown off the blade, slowed by drag.
- M_LightningArc: a cell of the arc sheet (args below), coloured by the particle. M_ElectricSpark: a round hot dot.

Lightweight emitters simulate in the component's space, so the effect moves with the blade, and lengths along
the blade are in the sword mesh's units (the hero draws it at BodyScale 2). The spawn box is sized from the
sword mesh. Sprite sizes are in world units.

args: [--sword 1] [--sheet Dungeon/Art/Weapons/FX/T_LightningArcs.png] [--frames 4] [--light 30] [--color R,G,B]
The sheet is a frames x frames grid of white bolts on black (brightness = density); the particle colours it.
"""
import argparse
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fx_niagara import (FLOAT1, bounds, build_system, color_curve, constant, custom, eal, f, import_sheet,  # noqa: E402
                        lib, make_writable, multiply, new_material, range2, save_material, sheet_cell,
                        size_curve, soft_edge, uniform_range)

parser = argparse.ArgumentParser()
parser.add_argument("--sword", type=int, default=1, help="DA_Sword_NN that gets the effect")
parser.add_argument("--sheet", default="Dungeon/Art/Weapons/FX/T_LightningArcs.png", help="relative to the project folder")
parser.add_argument("--frames", type=int, default=4, help="cells per row and column of the sheet")
parser.add_argument("--light", type=float, default=30.0, help="AttackLightIntensity in candelas (0 = no light)")
parser.add_argument("--color", default="0.45,0.7,1.0", help="AttackLightColor; the particles use a brighter version")
args = parser.parse_args(sys.argv[1:])

FX_DIR = "/Game/Characters/Weapons/FX"
MARKER = "LIGHTNING_BUILD_OK"
SWORD = f"Sword_{args.sword:02d}"
COLOR = [float(c) for c in args.color.split(",")]

def build_arc_material(sheet):
    """Additive: emissive = particle colour x its alpha x the sheet cell."""
    mat = new_material(FX_DIR, "M_LightningArc", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    # A random cell held for the arc's few frames: blending into the next cell would only cost a second read.
    shape, shape_out = sheet_cell(mat, sheet, blend=False)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, shape, shape_out, color, "A", -450, 0)
    lit = multiply(mat, faded, "", color, "RGB", -300, 0)
    emissive = multiply(mat, lit, "", soft_edge(mat, 5.0, -450, 300), "", -100, 0)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_LightningArc", MARKER)
    return mat


def build_spark_material():
    mat = new_material(FX_DIR, "M_ElectricSpark", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    dot = custom(mat, "Dot", "float d = saturate(1 - length(UV * 2 - 1));\nreturn d * d * d;",
                 [("UV", uv, "")], FLOAT1, -800, 0)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -800, 250)
    faded = multiply(mat, dot, "", color, "A", -550, 0)
    lit = multiply(mat, faded, "", color, "RGB", -350, 0)
    lib.connect_material_property(lit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_ElectricSpark", MARKER)
    return mat


def hdr(scale, alpha=1.0):
    """The effect colour, brightened so the core blooms; blue stays strongest."""
    return (COLOR[0] * scale, COLOR[1] * scale, COLOR[2] * scale, alpha)


def color_text(c):
    return (f"(Values=((R={f(c[0])},G={f(c[1])},B={f(c[2])},A={f(c[3])}),(R={f(c[0])},G={f(c[1])},B={f(c[2])},"
            f"A={f(c[3])})),ValuesTimeRange=(X=0.000000,Y=1.000000),Mode=NonUniformConstant)")


def blade_box():
    """Centre-relative half size of the sword mesh, in its own units; the hero puts the effect at the centre."""
    sm = eal.load_asset(f"/Game/Characters/Weapons/Swords/SM_{SWORD}")
    if sm is None:
        raise RuntimeError(f"missing SM_{SWORD}; run the character skill's import first")
    box = sm.get_bounding_box()
    half = [(box.max.x - box.min.x) / 2, (box.max.y - box.min.y) / 2, (box.max.z - box.min.z) / 2]
    unreal.log_warning(f"{MARKER} SM_{SWORD} bounds min={box.min} max={box.max}")
    return half


def build_lightning(material, sheet, half):
    # Along the blade (Z) almost to both ends, a little wider than the steel so arcs jump off its edges.
    size = (half[0] * 1.2, max(half[1] * 2, 4.0), half[2] * 1.8)
    margin = 60.0
    return build_system(FX_DIR, "NS_SwordLightning", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(70)}))",
        "FixedBounds": bounds((-half[0] - margin, -half[1] - margin, -half[2] - margin),
                              (half[0] + margin, half[1] + margin, half[2] + margin)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.05, 0.11),
            "SpriteSizeDistribution": range2(30, 65),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text(hdr(5.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Box",
            "BoxSize": (f"(Min=(X={f(size[0])},Y={f(size[1])},Z={f(size[2])}),Max=(X={f(size[0])},Y={f(size[1])},"
                        f"Z={f(size[2])}),Mode=NonUniformConstant,ChannelConstantsAndRanges=({f(size[0])},"
                        f"{f(size[1])},{f(size[2])}))"),
        },
        # A flash that dies away: full at birth, gone at the end of its few frames.
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1.3, 1.3, 1.3, 1.0)),
            (0.35, (1.0, 1.0, 1.0, 0.9)),
            (1.0, (0.6, 0.6, 0.6, 0.0)),
        ])},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.8), (1.0, 1.1)])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, sheet, args.frames, MARKER, blend=False)


def build_sparks(material, half):
    margin = 120.0
    return build_system(FX_DIR, "NS_SwordSparks", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(35)}))",
        "FixedBounds": bounds((-half[0] - margin, -half[1] - margin, -half[2] - margin),
                              (half[0] + margin, half[1] + margin, half[2] + margin)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.15, 0.35),
            "SpriteSizeDistribution": range2(3, 7),
            "ColorDistribution": color_text(hdr(8.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Box",
            "BoxSize": (f"(Min=(X={f(half[0])},Y={f(half[1] * 2)},Z={f(half[2] * 1.8)}),Max=(X={f(half[0])},"
                        f"Y={f(half[1] * 2)},Z={f(half[2] * 1.8)}),Mode=NonUniformConstant,"
                        f"ChannelConstantsAndRanges=({f(half[0])},{f(half[1] * 2)},{f(half[2] * 1.8)}))"),
        },
        # Thrown away from the blade's centre, then braked hard so they stay close to it.
        "AddVelocity": {
            "VelocityType": "FromPoint",
            "PointVelocityDistribution": uniform_range(80, 220),
        },
        "Drag": {"DragDistribution": constant(6.0)},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1, 1, 1, 1.0)),
            (0.6, (0.8, 0.8, 1.0, 0.7)),
            (1.0, (0.4, 0.5, 1.0, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, None, args.frames, MARKER)


make_writable(FX_DIR)
half = blade_box()
sheet = import_sheet(args.sheet, FX_DIR, "T_LightningArcs", MARKER, "nothing")
if sheet is None:
    raise RuntimeError(f"the arc sheet is missing: {args.sheet}")
lightning = build_lightning(build_arc_material(sheet), sheet, half)
sparks = build_sparks(build_spark_material(), half)

da_path = f"/Game/Characters/Weapons/DA_{SWORD}"
da = eal.load_asset(da_path)
if da is None:
    raise RuntimeError(f"missing {da_path}")
make_writable("/Game/Characters/Weapons")
da.set_editor_property("attack_effects", [lightning, sparks])
da.set_editor_property("attack_light_intensity", args.light)
da.set_editor_property("attack_light_color", unreal.LinearColor(COLOR[0], COLOR[1], COLOR[2], 1.0))
eal.save_loaded_asset(da)
unreal.log_warning(f"{MARKER} {da_path}: effects={[str(s) for s in da.get_editor_property('attack_effects')]} "
                   f"light={args.light} cd {COLOR}")

# The sheet arcs were compared with a procedural bolt for a while under these names; the bolt was dropped.
for name in ("NS_SwordLightningSheet", "M_LightningArcSheet"):
    if eal.does_asset_exist(f"{FX_DIR}/{name}"):
        eal.delete_asset(f"{FX_DIR}/{name}")
        unreal.log_warning(f"{MARKER} removed {name}")
