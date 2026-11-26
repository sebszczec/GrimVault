"""Build the frost attack effect of a sword in /Game/Characters/Weapons/FX and hook it into its data asset.

Run headless (editor closed) through the pythonscript commandlet, like ue_build_lightning.py. Needs the
GrimVault module built, for unreal.GrimVaultEditorTools and UGrimVaultWeaponData::AttackEffects.

AGrimVaultCharacter plays the weapon's AttackEffects at the centre of the sword mesh's bounds for as long as a
swing lasts, and fades a point light (AttackLightColor, AttackLightIntensity, AttackLightFlicker) in and out with them:
- NS_SwordFrostMist: translucent cold vapor enveloping the blade, drifting with curl noise.
- NS_SwordFrostCrystals: crisp additive hoarfrost crystal clusters and rime shards flashing along the steel.
- NS_SwordFrostGlints: shimmering diamond-dust ice flecks spraying off the blade.
- M_FrostCrystal, M_FrostMist, M_FrostGlint: sprite materials coloured by the particle.

Lightweight emitters simulate in the component's space, so the effect moves with the blade, and lengths along
the blade are in the sword mesh's units (the hero draws it at BodyScale 2). The spawn box is sized from the
sword mesh. Sprite sizes are in world units.

args: [--sword 2] [--crystal-sheet Dungeon/Art/Weapons/FX/T_FrostCrystals.png]
      [--mist-sheet Dungeon/Art/FX/T_SmokePuffs.png] [--frames 4] [--light 25] [--flicker 0.15]
      [--color 0.55,0.88,1.0]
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
parser.add_argument("--sword", type=int, default=2, help="DA_Sword_NN that gets the effect")
parser.add_argument("--crystal-sheet", default="Dungeon/Art/Weapons/FX/T_FrostCrystals.png",
                    help="relative to the project folder")
parser.add_argument("--mist-sheet", default="Dungeon/Art/FX/T_SmokePuffs.png",
                    help="relative to the project folder")
parser.add_argument("--frames", type=int, default=4, help="cells per row and column of each sheet")
parser.add_argument("--light", type=float, default=25.0, help="AttackLightIntensity in candelas (0 = no light)")
parser.add_argument("--flicker", type=float, default=0.15, help="AttackLightFlicker (0 = smooth, 1 = electric)")
parser.add_argument("--color", default="0.55,0.88,1.0", help="AttackLightColor; the particles use a brighter version")
args = parser.parse_args(sys.argv[1:])

FX_DIR = "/Game/Characters/Weapons/FX"
MARKER = "FROST_BUILD_OK"
SWORD = f"Sword_{args.sword:02d}"
COLOR = [float(c) for c in args.color.split(",")]


def build_crystal_material(sheet):
    """Additive: emissive = particle colour x its alpha x the crystal sheet cell."""
    mat = new_material(FX_DIR, "M_FrostCrystal", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    shape, shape_out = sheet_cell(mat, sheet, blend=False)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, shape, shape_out, color, "A", -450, 0)
    lit = multiply(mat, faded, "", color, "RGB", -300, 0)
    emissive = multiply(mat, lit, "", soft_edge(mat, 5.0, -450, 300), "", -100, 0)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_FrostCrystal", MARKER)
    return mat


def build_mist_material(sheet):
    """Translucent: freezing vapor coloured by particle, faded softly near geometry."""
    mat = new_material(FX_DIR, "M_FrostMist", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("used_with_niagara_sprites", True)
    puff, puff_out = sheet_cell(mat, sheet, blend=False)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, puff, puff_out, color, "A", -450, 0)
    opacity = multiply(mat, faded, "", soft_edge(mat, 12.0, -450, 300), "", -200, 0)
    lib.connect_material_property(color, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    save_material(mat, FX_DIR, "M_FrostMist", MARKER)
    return mat


def build_glint_material():
    """Additive diamond-dust star glint."""
    mat = new_material(FX_DIR, "M_FrostGlint", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    glint = custom(mat, "IceGlint",
                   "float2 p = abs(UV * 2 - 1);\n"
                   "float core = saturate(1 - length(p));\n"
                   "float star = saturate(1 - (p.x + p.y));\n"
                   "return core * core * core * 0.7 + star * star * star * star * 0.6;",
                   [("UV", uv, "")], FLOAT1, -800, 0)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -800, 250)
    faded = multiply(mat, glint, "", color, "A", -550, 0)
    lit = multiply(mat, faded, "", color, "RGB", -350, 0)
    lib.connect_material_property(lit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_FrostGlint", MARKER)
    return mat


def hdr(scale, alpha=1.0):
    """The effect colour, brightened so the ice cores bloom."""
    return (COLOR[0] * scale, COLOR[1] * scale, COLOR[2] * scale, alpha)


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


def build_mist(material, sheet, half):
    size = (half[0] * 1.1, max(half[1] * 2.0, 4.0), half[2] * 1.85)
    margin = 90.0
    return build_system(FX_DIR, "NS_SwordFrostMist", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(35)}))",
        "FixedBounds": bounds((-half[0] - margin, -half[1] - margin, -half[2] - margin),
                              (half[0] + margin, half[1] + margin, half[2] + margin)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.25, 0.50),
            "SpriteSizeDistribution": range2(24, 44),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((0.70, 0.92, 1.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Box",
            "BoxSize": box_text(*size),
        },
        "AddVelocity": {
            "VelocityType": "FromPoint",
            "PointVelocityDistribution": uniform_range(20, 55),
        },
        "Drag": {"DragDistribution": constant(3.0)},
        "CurlNoiseForce": {"NoiseStrength": "20.000000", "NoiseFrequency": "30.000000"},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-45, 45)},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.55), (0.35, 1.0), (1.0, 1.35)])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1.0, 1.0, 1.0, 0.0)),
            (0.18, (1.0, 1.0, 1.0, 0.38)),
            (0.65, (0.85, 0.95, 1.0, 0.24)),
            (1.0, (0.7, 0.85, 1.0, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "ViewDepth",
    }, sheet, args.frames, MARKER, blend=False)


def build_crystals(material, sheet, half):
    size = (half[0] * 1.15, max(half[1] * 2.0, 4.0), half[2] * 1.85)
    margin = 70.0
    return build_system(FX_DIR, "NS_SwordFrostCrystals", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(55)}))",
        "FixedBounds": bounds((-half[0] - margin, -half[1] - margin, -half[2] - margin),
                              (half[0] + margin, half[1] + margin, half[2] + margin)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.18, 0.38),
            "SpriteSizeDistribution": range2(18, 38),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text(hdr(3.2)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Box",
            "BoxSize": box_text(*size),
        },
        "AddVelocity": {
            "VelocityType": "FromPoint",
            "PointVelocityDistribution": uniform_range(15, 55),
        },
        "Drag": {"DragDistribution": constant(4.0)},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-45, 45)},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([
            (0.0, 0.25), (0.18, 1.0), (0.75, 0.95), (1.0, 0.3),
        ])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1.2, 1.3, 1.4, 0.0)),
            (0.15, (1.15, 1.25, 1.35, 1.0)),
            (0.65, (0.75, 0.95, 1.1, 0.85)),
            (1.0, (0.35, 0.65, 0.95, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, sheet, args.frames, MARKER, blend=False)


def build_glints(material, half):
    size = (half[0] * 1.1, max(half[1] * 2.0, 4.0), half[2] * 1.85)
    margin = 120.0
    return build_system(FX_DIR, "NS_SwordFrostGlints", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(40)}))",
        "FixedBounds": bounds((-half[0] - margin, -half[1] - margin, -half[2] - margin),
                              (half[0] + margin, half[1] + margin, half[2] + margin)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.25, 0.55),
            "SpriteSizeDistribution": range2(5, 11),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text(hdr(5.5)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Box",
            "BoxSize": box_text(*size),
        },
        "AddVelocity": {
            "VelocityType": "FromPoint",
            "PointVelocityDistribution": uniform_range(45, 130),
        },
        "Drag": {"DragDistribution": constant(4.5)},
        "CurlNoiseForce": {"NoiseStrength": "35.000000", "NoiseFrequency": "35.000000"},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-90, 90)},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1.2, 1.3, 1.4, 0.0)),
            (0.12, (1.2, 1.3, 1.4, 1.0)),
            (0.65, (0.7, 0.95, 1.2, 0.75)),
            (1.0, (0.35, 0.65, 1.0, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, None, args.frames, MARKER)


make_writable(FX_DIR)
half = blade_box()
crystal_sheet = import_sheet(args.crystal_sheet, FX_DIR, "T_FrostCrystals", MARKER, "nothing")
if crystal_sheet is None:
    raise RuntimeError(f"the crystal sheet is missing: {args.crystal_sheet}")
mist_sheet = import_sheet(args.mist_sheet, FX_DIR, "T_FrostMist", MARKER, "nothing")
if mist_sheet is None:
    raise RuntimeError(f"the mist sheet is missing: {args.mist_sheet}")

mist = build_mist(build_mist_material(mist_sheet), mist_sheet, half)
crystals = build_crystals(build_crystal_material(crystal_sheet), crystal_sheet, half)
glints = build_glints(build_glint_material(), half)

da_path = f"/Game/Characters/Weapons/DA_{SWORD}"
da = eal.load_asset(da_path)
if da is None:
    raise RuntimeError(f"missing {da_path}")
make_writable("/Game/Characters/Weapons")
da.set_editor_property("attack_effects", [mist, crystals, glints])
da.set_editor_property("attack_light_intensity", args.light)
da.set_editor_property("attack_light_color", unreal.LinearColor(COLOR[0], COLOR[1], COLOR[2], 1.0))
da.set_editor_property("attack_light_flicker", args.flicker)
eal.save_loaded_asset(da)
unreal.log_warning(f"{MARKER} {da_path}: effects={[str(s) for s in da.get_editor_property('attack_effects')]} "
                   f"light={args.light} cd flicker={args.flicker} {COLOR}")
