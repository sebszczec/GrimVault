"""Build the flaming sword attack effect in /Game/Characters/Weapons/FX and hook it into its data asset.

Run headless (editor closed) through the pythonscript commandlet, like ue_build_frost.py. Needs the
GrimVault module built, for unreal.GrimVaultEditorTools and UGrimVaultWeaponData::AttackEffects.

AGrimVaultCharacter plays the weapon's AttackEffects at the centre of the sword mesh's bounds for as long as a
swing lasts, and fades a point light (AttackLightColor, AttackLightIntensity, AttackLightFlicker) in and out with them:
- NS_SwordFireSmoke: subtle dark soot/heat smoke around the blade.
- NS_SwordFlames: blazing yellow-orange-crimson flame tongues wrapping the blade.
- NS_SwordEmbers: hot glowing cinders flung off the blade with curl noise and drag.
- M_SwordFlame, M_SwordFireSmoke, M_SwordEmber: sprite materials coloured by the particle.

Lightweight emitters simulate in the component's space, so the effect moves with the blade, and lengths along
the blade are in the sword mesh's units (the hero draws it at BodyScale 2). The spawn box is sized from the
sword mesh. Sprite sizes are in world units.

args: [--sword 3] [--flame-sheet Dungeon/Art/Weapons/FX/T_SwordFlames.png]
      [--smoke-sheet Dungeon/Art/FX/T_SmokePuffs.png] [--frames 4] [--light 35] [--flicker 0.55]
      [--color 1.0,0.42,0.12]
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
parser.add_argument("--sword", type=int, default=3, help="DA_Sword_NN that gets the effect")
parser.add_argument("--flame-sheet", default="Dungeon/Art/Weapons/FX/T_SwordFlames.png",
                    help="relative to the project folder")
parser.add_argument("--smoke-sheet", default="Dungeon/Art/FX/T_SmokePuffs.png",
                    help="relative to the project folder")
parser.add_argument("--frames", type=int, default=4, help="cells per row and column of each sheet")
parser.add_argument("--light", type=float, default=35.0, help="AttackLightIntensity in candelas (0 = no light)")
parser.add_argument("--flicker", type=float, default=0.55, help="AttackLightFlicker (0 = smooth, 1 = electric)")
parser.add_argument("--color", default="1.0,0.42,0.12", help="AttackLightColor")
args = parser.parse_args(sys.argv[1:])

FX_DIR = "/Game/Characters/Weapons/FX"
MARKER = "FIRE_SWORD_BUILD_OK"
SWORD = f"Sword_{args.sword:02d}"
COLOR = [float(c) for c in args.color.split(",")]


def build_flame_material(sheet):
    """Additive: emissive = particle colour x its alpha x the flame sheet cell."""
    mat = new_material(FX_DIR, "M_SwordFlame", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    shape, shape_out = sheet_cell(mat, sheet, blend=False)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, shape, shape_out, color, "A", -450, 0)
    lit = multiply(mat, faded, "", color, "RGB", -300, 0)
    emissive = multiply(mat, lit, "", soft_edge(mat, 6.0, -450, 300), "", -100, 0)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_SwordFlame", MARKER)
    return mat


def build_smoke_material(sheet):
    """Translucent: dark soot smoke coloured by particle, faded softly near geometry."""
    mat = new_material(FX_DIR, "M_SwordFireSmoke", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("used_with_niagara_sprites", True)
    puff, puff_out = sheet_cell(mat, sheet, blend=False)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, puff, puff_out, color, "A", -450, 0)
    opacity = multiply(mat, faded, "", soft_edge(mat, 12.0, -450, 300), "", -200, 0)
    lib.connect_material_property(color, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    save_material(mat, FX_DIR, "M_SwordFireSmoke", MARKER)
    return mat


def build_ember_material():
    """Additive hot glowing cinder dot."""
    mat = new_material(FX_DIR, "M_SwordEmber", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    dot = custom(mat, "EmberDot", "float d = saturate(1 - length(UV * 2 - 1));\nreturn d * d * d;",
                 [("UV", uv, "")], FLOAT1, -800, 0)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -800, 250)
    faded = multiply(mat, dot, "", color, "A", -550, 0)
    lit = multiply(mat, faded, "", color, "RGB", -350, 0)
    lib.connect_material_property(lit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_SwordEmber", MARKER)
    return mat


def color_text(c):
    return (f"(Values=((R={f(c[0])},G={f(c[1])},B={f(c[2])},A={f(c[3])}),(R={f(c[0])},G={f(c[1])},B={f(c[2])},"
            f"A={f(c[3])})),ValuesTimeRange=(X=0.000000,Y=1.000000),Mode=NonUniformConstant)")


def box_text(sx, sy, sz):
    return (f"(Min=(X={f(sx)},Y={f(sy)},Z={f(sz)}),Max=(X={f(sx)},Y={f(sy)},Z={f(sz)}),"
            f"Mode=NonUniformConstant,ChannelConstantsAndRanges=({f(sx)},{f(sy)},{f(sz)}))")


def blade_box():
    """Centre-relative half size of the sword mesh, in its own units; the hero puts the effect at the centre."""
    sm = eal.load_asset(f"/Game/Characters/Weapons/Swords/SM_{SWORD}")
    if sm is None:
        raise RuntimeError(f"missing SM_{SWORD}; run the character skill's import first")
    box = sm.get_bounding_box()
    half = [(box.max.x - box.min.x) / 2, (box.max.y - box.min.y) / 2, (box.max.z - box.min.z) / 2]
    unreal.log_warning(f"{MARKER} SM_{SWORD} bounds min={box.min} max={box.max}")
    return half


def build_smoke(material, sheet, half):
    size = (half[0] * 0.95, max(half[1] * 2.0, 4.0), half[2] * 1.55)
    margin = 90.0
    return build_system(FX_DIR, "NS_SwordFireSmoke", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(25)}))",
        "FixedBounds": bounds((-half[0] - margin, -half[1] - margin, -half[2] - margin),
                              (half[0] + margin, half[1] + margin, half[2] + margin)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.30, 0.55),
            "SpriteSizeDistribution": range2(22, 40),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((0.18, 0.12, 0.09, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Box",
            "BoxSize": box_text(*size),
        },
        "AddVelocity": {
            "VelocityType": "FromPoint",
            "PointVelocityDistribution": uniform_range(25, 65),
        },
        "Drag": {"DragDistribution": constant(2.5)},
        "CurlNoiseForce": {"NoiseStrength": "28.000000", "NoiseFrequency": "25.000000"},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-50, 50)},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.6), (0.4, 1.0), (1.0, 1.45)])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1.0, 1.0, 1.0, 0.0)),
            (0.2, (1.0, 1.0, 1.0, 0.32)),
            (0.65, (0.8, 0.75, 0.7, 0.2)),
            (1.0, (0.5, 0.5, 0.5, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "ViewDepth",
    }, sheet, args.frames, MARKER, blend=False)


def build_flames(material, sheet, half):
    size = (half[0] * 0.95, max(half[1] * 2.0, 4.0), half[2] * 1.55)
    margin = 80.0
    return build_system(FX_DIR, "NS_SwordFlames", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(75)}))",
        "FixedBounds": bounds((-half[0] - margin, -half[1] - margin, -half[2] - margin),
                              (half[0] + margin, half[1] + margin, half[2] + margin)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.16, 0.32),
            "SpriteSizeDistribution": range2(26, 48),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((1.0, 1.0, 1.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Box",
            "BoxSize": box_text(*size),
        },
        "AddVelocity": {
            "VelocityType": "FromPoint",
            "PointVelocityDistribution": uniform_range(20, 70),
        },
        "Drag": {"DragDistribution": constant(3.5)},
        "CurlNoiseForce": {"NoiseStrength": "40.000000", "NoiseFrequency": "35.000000"},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-90, 90)},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([
            (0.0, 0.45), (0.2, 1.05), (0.7, 0.9), (1.0, 0.35),
        ])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (3.2, 1.8, 0.45, 0.0)),
            (0.12, (3.0, 1.25, 0.22, 1.0)),
            (0.42, (2.4, 0.55, 0.06, 0.88)),
            (0.75, (1.2, 0.14, 0.02, 0.50)),
            (1.0, (0.45, 0.03, 0.005, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, sheet, args.frames, MARKER, blend=False)


def build_embers(material, half):
    size = (half[0] * 0.95, max(half[1] * 2.0, 4.0), half[2] * 1.55)
    margin = 130.0
    return build_system(FX_DIR, "NS_SwordEmbers", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(45)}))",
        "FixedBounds": bounds((-half[0] - margin, -half[1] - margin, -half[2] - margin),
                              (half[0] + margin, half[1] + margin, half[2] + margin)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.28, 0.65),
            "SpriteSizeDistribution": range2(4, 9),
            "ColorDistribution": color_text((1.0, 1.0, 1.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Box",
            "BoxSize": box_text(*size),
        },
        "AddVelocity": {
            "VelocityType": "FromPoint",
            "PointVelocityDistribution": uniform_range(60, 170),
        },
        "Drag": {"DragDistribution": constant(3.8)},
        "CurlNoiseForce": {"NoiseStrength": "55.000000", "NoiseFrequency": "30.000000"},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (6.5, 3.2, 0.6, 0.0)),
            (0.10, (6.0, 2.4, 0.35, 1.0)),
            (0.55, (3.8, 0.9, 0.08, 0.85)),
            (1.0, (1.2, 0.15, 0.01, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, None, args.frames, MARKER)


make_writable(FX_DIR)
half = blade_box()
flame_sheet = import_sheet(args.flame_sheet, FX_DIR, "T_SwordFlames", MARKER, "nothing")
if flame_sheet is None:
    raise RuntimeError(f"the flame sheet is missing: {args.flame_sheet}")
smoke_sheet = import_sheet(args.smoke_sheet, FX_DIR, "T_SwordSmoke", MARKER, "nothing")
if smoke_sheet is None:
    raise RuntimeError(f"the smoke sheet is missing: {args.smoke_sheet}")

smoke = build_smoke(build_smoke_material(smoke_sheet), smoke_sheet, half)
flames = build_flames(build_flame_material(flame_sheet), flame_sheet, half)
embers = build_embers(build_ember_material(), half)

da_path = f"/Game/Characters/Weapons/DA_{SWORD}"
da = eal.load_asset(da_path)
if da is None:
    raise RuntimeError(f"missing {da_path}")
make_writable("/Game/Characters/Weapons")
da.set_editor_property("attack_effects", [smoke, flames, embers])
da.set_editor_property("attack_light_intensity", args.light)
da.set_editor_property("attack_light_color", unreal.LinearColor(COLOR[0], COLOR[1], COLOR[2], 1.0))
da.set_editor_property("attack_light_flicker", args.flicker)
eal.save_loaded_asset(da)
unreal.log_warning(f"{MARKER} {da_path}: effects={[str(s) for s in da.get_editor_property('attack_effects')]} "
                   f"light={args.light} cd flicker={args.flicker} {COLOR}")
