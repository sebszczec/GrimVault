"""Build the torch fire in /Game/Dungeon/FX: two Niagara particle systems and their materials.

Run headless (editor closed) through the pythonscript commandlet, like ue_build_tile.py. Needs the
GrimVault module built, for unreal.GrimVaultEditorTools.

AGrimVaultTorch plays both systems at the flame's base, over the M_TorchGlow halo:
- NS_TorchFire: ~50 additive flame puffs a second, rising in a narrow cone with curl noise,
  thinning as they go and cooling from yellow through orange to deep red.
- NS_TorchSmoke: a few translucent grey puffs a second from above the flame tip, rising slowly,
  drifting off the wall and spreading as they fade. Thin, so the dark climate stays.
- M_FireParticle / M_SmokeParticle: sprite materials whose shape is a puff sheet when one exists
  (args below), otherwise a procedural round puff broken up by noise that differs per particle.
  Colour and alpha come from the particle, so the systems set the look.
- M_TorchGlow: unlit, additive soft radial halo in Color x GlowStrength x Brightness.

The systems are "lightweight" (stateless) emitters copied from Niagara's FountainLightweight template.
Their settings live in protected properties that Python cannot reach, so they are written as text
through UGrimVaultEditorTools (the format the details panel uses for Copy and Paste). Everything here is
rebuilt on every run; tune the numbers below, rerun, and the torches pick them up.

args: [--fire-sheet Dungeon/Art/FX/T_FirePuffs.png] [--smoke-sheet Dungeon/Art/FX/T_SmokePuffs.png] [--frames 4] [--scale 2]
--scale multiplies every length (sprite sizes, spawn radius, speeds, forces, bounds) but not the lifetimes, so the
fire keeps its timing and only grows; it matches the torch actor's Scale (the sconce model is scaled there).
A sheet is a frames x frames grid of white shapes on black (brightness = density); a missing file
means the procedural puff. Each particle shows a random cell, so the sheet's variety is what makes
the fire look alive.
"""
import argparse
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fx_niagara import (FLOAT1, asset_tools, bounds, build_system, color_curve, constant, custom, eal, f,  # noqa: E402
                        import_sheet, lib, make_writable, multiply, new_material, range2, save_material, scalar,
                        sheet_cell, size_curve, soft_edge, uniform_range, vector3)

parser = argparse.ArgumentParser()
parser.add_argument("--fire-sheet", default="Dungeon/Art/Weapons/FX/T_SwordFlames.png", help="relative to the project folder")
parser.add_argument("--smoke-sheet", default="Dungeon/Art/FX/T_SmokePuffs.png", help="relative to the project folder")
parser.add_argument("--frames", type=int, default=4, help="cells per row and column of each sheet")
parser.add_argument("--scale", type=float, default=2.0, help="flame and smoke size, matching AGrimVaultTorch::Scale")
args = parser.parse_args(sys.argv[1:])

FX_DIR = "/Game/Dungeon/FX"
MARKER = "FIRE_BUILD_OK"
S = args.scale


# A round puff, ragged at the edge, with soft value noise that drifts over the particle's life.
# Seed (Particle Random, 0..1) makes every particle's shape different.
PUFF = """
float2 p = UV * 2 - 1;
float r = length(p);
float2 q = UV * Scale + Seed * 37.0 + float2(0, -Time * Speed);
float2 i = floor(q), f = frac(q);
float2 u = f * f * (3 - 2 * f);
#define H(c) frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453)
float n = lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);
q = q * 2.1 + 5.3;
i = floor(q); f = frac(q); u = f * f * (3 - 2 * f);
n = n * 0.65 + 0.35 * lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);
#undef H
float body = saturate(1 - r);
return saturate(body * body * (0.3 + 1.4 * n) - Cut * (1 - body));
"""


def particle_puff(mat, scale, speed, cut):
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    seed = lib.create_material_expression(mat, unreal.MaterialExpressionParticleRandom, -1000, 100)
    time = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -1000, 200)
    return custom(mat, "Puff", PUFF, [
        ("UV", uv, ""), ("Seed", seed, ""), ("Time", time, ""),
        ("Scale", scalar(mat, "NoiseScale", scale, -1000, 300), ""),
        ("Speed", scalar(mat, "NoiseSpeed", speed, -1000, 400), ""),
        ("Cut", scalar(mat, "EdgeCut", cut, -1000, 500), ""),
    ], FLOAT1, -700, 0)


def particle_shape(mat, sheet, scale, speed, cut, blend=True):
    """The particle's density 0..1: the sheet cell the particle shows, or the procedural puff."""
    if sheet is None:
        return particle_puff(mat, scale, speed, cut), ""
    return sheet_cell(mat, sheet, blend=blend)


def build_fire_material(sheet):
    """Additive: emissive = particle colour x its alpha x shape. Colours above 1 make the core glow."""
    mat = new_material(FX_DIR, "M_FireParticle", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    puff, puff_out = particle_shape(mat, sheet, 3.0, 1.5, 0.45, blend=False)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, puff, puff_out, color, "A", -450, 0)
    lit = multiply(mat, faded, "", color, "RGB", -300, 0)
    emissive = multiply(mat, lit, "", soft_edge(mat, 10.0, -450, 300), "", -100, 0)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_FireParticle", MARKER)
    return mat


def build_smoke_material(sheet):
    """Translucent: colour from the particle, opacity = its alpha x puff, faded near geometry."""
    mat = new_material(FX_DIR, "M_SmokeParticle", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("used_with_niagara_sprites", True)
    puff, puff_out = particle_shape(mat, sheet, 2.0, 0.4, 0.2)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, puff, puff_out, color, "A", -450, 0)
    opacity = multiply(mat, faded, "", soft_edge(mat, 30.0, -450, 300), "", -200, 0)
    lib.connect_material_property(color, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    save_material(mat, FX_DIR, "M_SmokeParticle", MARKER)
    return mat


def build_ember_material():
    """Additive hot glowing cinder dot."""
    mat = new_material(FX_DIR, "M_TorchEmber", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    dot = custom(mat, "EmberDot", "float d = saturate(1 - length(UV * 2 - 1));\nreturn d * d * d;",
                 [("UV", uv, "")], FLOAT1, -800, 0)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -800, 250)
    faded = multiply(mat, dot, "", color, "A", -550, 0)
    lit = multiply(mat, faded, "", color, "RGB", -350, 0)
    lib.connect_material_property(lit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_TorchEmber", MARKER)
    return mat


def build_soot_material():
    """Deferred decal: soft rising soot smudge behind and above a wall sconce."""
    path = f"{FX_DIR}/M_TorchSoot"
    if eal.does_asset_exist(path):
        mat = eal.load_asset(path)
        lib.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset("M_TorchSoot", FX_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    base = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -350, -200)
    base.set_editor_property("constant", unreal.LinearColor(0.015, 0.014, 0.013, 1.0))
    rough = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -350, 150)
    rough.set_editor_property("r", 0.95)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -950, 0)
    alpha = custom(mat, "SootAlpha", "\n".join([
        "float x = (UV.x - 0.5) * 2.0;",
        "float y = UV.y;",  # 0 = top of decal, 1 = bottom near sconce basket
        "float width = lerp(0.32, 0.85, y);",
        "float horiz = saturate(1.0 - abs(x) / width);",
        "float vert = smoothstep(0.0, 0.62, y) * smoothstep(1.0, 0.80, y);",
        "float2 q = UV * float2(3.5, 2.5);",
        "float2 i = floor(q), f = frac(q);",
        "float2 u = f * f * (3.0 - 2.0 * f);",
        "#define H(c) frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453)",
        "float n = lerp(lerp(H(i), H(i + float2(1, 0)), u.x), lerp(H(i + float2(0, 1)), H(i + 1), u.x), u.y);",
        "#undef H",
        "return saturate(horiz * horiz * vert * (0.65 + 0.55 * n) * Strength);",
    ]), [("UV", uv, ""), ("Strength", scalar(mat, "Strength", 0.42, -950, 200), "")], FLOAT1, -550, 0)

    lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    save_material(mat, FX_DIR, "M_TorchSoot", MARKER)
    return mat


def build_glow():
    mat = new_material(FX_DIR, "M_TorchGlow", unreal.BlendMode.BLEND_ADDITIVE)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    falloff = custom(mat, "GlowFalloff", "float d = saturate(1 - length(UV * 2 - 1));\nreturn d * d * d;",
                     [("UV", uv, "")], FLOAT1, -800, 0)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -800, 200)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1.0, 0.24, 0.04, 1.0))
    tinted = multiply(mat, falloff, "", color, "", -550, 0)
    strong = multiply(mat, tinted, "", scalar(mat, "GlowStrength", 0.18, -800, 400), "", -400, 0)
    lit = multiply(mat, strong, "", scalar(mat, "Brightness", 1.0, -800, 500), "", -250, 0)
    emissive = multiply(mat, lit, "", soft_edge(mat, 15.0, -400, 300), "", -100, 0)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_TorchGlow", MARKER)


def build_fire(material, sheet):
    # The torch's X axis points away from the wall, Z up; the system sits at the flame's base.
    build_system(FX_DIR, "NS_TorchFire", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(38)}))",
        "FixedBounds": bounds((-90 * S, -90 * S, -40 * S), (90 * S, 90 * S, 200 * S)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.35, 0.6),
            "SpriteSizeDistribution": range2(36 * S, 52 * S),
            # Upright, so the stretched puffs read as tongues of flame.
            "SpriteRotationDistribution": uniform_range(-12, 12),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(0, 8 * S),
        },
        "AddVelocity": {
            "VelocityType": "InCone",
            "ConeVelocityDistribution": uniform_range(110 * S, 160 * S),
            "ConeAngle": "9.000000",
        },
        # Hot gas keeps rising and speeds up a little; drag keeps it from shooting away.
        "AccelerationForce": {"AccelerationDistribution": vector3(0, 0, 140 * S)},
        "Drag": {"DragDistribution": constant(0.6)},
        "CurlNoiseForce": {"NoiseStrength": f(60 * S), "NoiseFrequency": "40.000000"},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-30, 30)},
        # Taller than wide; a fat base that thins to tongues at the top.
        "ScaleSpriteSize": {"ScaleDistribution": size_curve(
            [(0.0, 0.50), (0.2, 0.72), (1.0, 0.18)],
            [(0.0, 0.70), (0.2, 1.15), (1.0, 0.55)])},
        # Yellow core, orange body, deep red tips that fade out. Many puffs overlap and add up,
        # so the colours stay moderate; much higher and the flame clips to a white blob.
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (2.4, 1.15, 0.25, 0.0)),
            (0.12, (2.3, 0.85, 0.14, 1.0)),
            (0.45, (1.8, 0.35, 0.04, 0.82)),
            (0.8, (0.75, 0.08, 0.01, 0.42)),
            (1.0, (0.25, 0.02, 0.004, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, sheet, args.frames, MARKER, blend=False)


def build_smoke(material, sheet):
    # Starts above the flame tip (the actor places the component), drifts up and away from the wall.
    build_system(FX_DIR, "NS_TorchSmoke", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(6)}))",
        "FixedBounds": bounds((-120 * S, -120 * S, -20 * S), (220 * S, 120 * S, 320 * S)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(1.3, 2.1),
            "SpriteSizeDistribution": range2(20 * S, 28 * S),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": ("(Values=((R=1.000000,G=1.000000,B=1.000000,A=1.000000),"
                                  "(R=1.000000,G=1.000000,B=1.000000,A=1.000000)),ValuesTimeRange=(X=0.000000,Y=1.000000),"
                                  "Mode=NonUniformConstant)"),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(0, 5 * S),
        },
        "AddVelocity": {
            "VelocityType": "InCone",
            "ConeVelocityDistribution": uniform_range(30 * S, 50 * S),
            "ConeAngle": "12.000000",
        },
        "AccelerationForce": {"AccelerationDistribution": vector3(10 * S, 0, 8 * S)},
        "Drag": {"DragDistribution": constant(0.4)},
        "CurlNoiseForce": {"NoiseStrength": f(25 * S), "NoiseFrequency": "25.000000"},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-25, 25)},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.75), (1.0, 2.4)])},
        # Faint warm glow only at the base near the fire, quickly cooling to dark soot so it never glows grey in the void.
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (0.08, 0.038, 0.015, 0.0)),
            (0.18, (0.055, 0.026, 0.012, 0.26)),
            (0.50, (0.018, 0.016, 0.018, 0.20)),
            (1.0, (0.010, 0.010, 0.012, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "ViewDepth",
    }, sheet, args.frames, MARKER)


def build_embers(material):
    build_system(FX_DIR, "NS_TorchEmbers", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(12)}))",
        "FixedBounds": bounds((-110 * S, -110 * S, -20 * S), (180 * S, 110 * S, 260 * S)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.8, 1.8),
            "SpriteSizeDistribution": range2(3.0 * S, 5.5 * S),
            "ColorDistribution": ("(Values=((R=1.000000,G=1.000000,B=1.000000,A=1.000000),"
                                  "(R=1.000000,G=1.000000,B=1.000000,A=1.000000)),ValuesTimeRange=(X=0.000000,Y=1.000000),"
                                  "Mode=NonUniformConstant)"),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(0, 10 * S),
        },
        "AddVelocity": {
            "VelocityType": "InCone",
            "ConeVelocityDistribution": uniform_range(65 * S, 125 * S),
            "ConeAngle": "22.000000",
        },
        "AccelerationForce": {"AccelerationDistribution": vector3(6 * S, 0, 35 * S)},
        "Drag": {"DragDistribution": constant(1.4)},
        "CurlNoiseForce": {"NoiseStrength": f(45 * S), "NoiseFrequency": "30.000000"},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (6.0, 2.2, 0.3, 0.0)),
            (0.12, (5.5, 1.9, 0.22, 1.0)),
            (0.60, (2.5, 0.45, 0.04, 0.7)),
            (1.0, (0.5, 0.05, 0.0, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, None, args.frames, MARKER)


make_writable(FX_DIR)
build_glow()
build_soot_material()
fire_sheet = import_sheet(args.fire_sheet, FX_DIR, "T_FirePuffs", MARKER, "the procedural puff")
smoke_sheet = import_sheet(args.smoke_sheet, FX_DIR, "T_SmokePuffs", MARKER, "the procedural puff")
build_fire(build_fire_material(fire_sheet), fire_sheet)
build_smoke(build_smoke_material(smoke_sheet), smoke_sheet)
build_embers(build_ember_material())

# Earlier versions drew the flame as flipbook cards; that material is no longer used.
if eal.does_asset_exist(f"{FX_DIR}/M_TorchFlame"):
    eal.delete_asset(f"{FX_DIR}/M_TorchFlame")
    unreal.log_warning("FIRE_BUILD_OK removed M_TorchFlame")
