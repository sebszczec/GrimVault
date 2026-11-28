"""Build FireGolem's Lava Vomit VFX and Lava Pool decal assets in /Game/Characters/FireGolem/FX.

Run headless (editor closed) through the pythonscript commandlet, like ue_build_fire_sword.py.
Needs the GrimVault module built for unreal.GrimVaultEditorTools.

Assets built in /Game/Characters/FireGolem/FX:
- Textures: T_LavaGlobs (4x4 grayscale), T_LavaPool_Mask (1x1 clamped), T_LavaCrust_Tile (seamless)
- Materials:
  - M_LavaVomitCore (Translucent unlit molten stream with dark crust edges + bright core)
  - M_LavaDroplet (Additive unlit HDR lava droplets from T_LavaGlobs)
  - M_LavaSmoke (Translucent unlit ash/sulphur smoke reusing /Game/Dungeon/FX/T_SmokePuffs)
  - M_LavaPoolEmber (Additive unlit procedural ember dot for floor pool embers)
  - M_LavaPool_Decal (DeferredDecal translucent churning/cooling magma puddle)
- Niagara systems (FountainLightweight stateless emitters):
  - NS_LavaVomitCore
  - NS_LavaVomitDroplets
  - NS_LavaVomitSmoke
  - NS_LavaPoolEmbers
"""
import argparse
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fx_niagara import (FLOAT1, bounds, build_system, color_curve, constant, custom, eal, f, import_sheet,  # noqa: E402
                        lib, make_writable, multiply, new_material, range2, save_material, scalar, sheet_cell,
                        size_curve, soft_edge, uniform_range, vector3)

FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
FLOAT2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2

parser = argparse.ArgumentParser()
parser.add_argument("--globs-sheet", default="Dungeon/Art/FireGolem/FX/T_LavaGlobs.png")
parser.add_argument("--pool-mask", default="Dungeon/Art/FireGolem/FX/T_LavaPool_Mask.png")
parser.add_argument("--crust-tile", default="Dungeon/Art/FireGolem/FX/T_LavaCrust_Tile.png")
parser.add_argument("--frames", type=int, default=4)
args = parser.parse_args(sys.argv[1:])

FX_DIR = "/Game/Characters/FireGolem/FX"
MARKER = "LAVA_BUILD_OK"


def non_uniform_range_vec3(lo, hi):
    return (f"(Min=(X={f(lo[0])},Y={f(lo[1])},Z={f(lo[2])}),"
            f"Max=(X={f(hi[0])},Y={f(hi[1])},Z={f(hi[2])}),"
            f"Mode=NonUniformRange,"
            f"ChannelConstantsAndRanges=({f(lo[0])},{f(lo[1])},{f(lo[2])},{f(hi[0])},{f(hi[1])},{f(hi[2])}))")


def color_text(c):
    return (f"(Values=((R={f(c[0])},G={f(c[1])},B={f(c[2])},A={f(c[3])}),"
            f"(R={f(c[0])},G={f(c[1])},B={f(c[2])},A={f(c[3])})),"
            f"ValuesTimeRange=(X=0.000000,Y=1.000000),Mode=NonUniformConstant)")


def import_gray_texture(rel_path, name, clamp=False):
    tex = import_sheet(rel_path, FX_DIR, name, MARKER, "error")
    if tex is None:
        raise RuntimeError(f"missing source texture: {rel_path}")
    addr = unreal.TextureAddress.TA_CLAMP if clamp else unreal.TextureAddress.TA_WRAP
    tex.set_editor_property("address_x", addr)
    tex.set_editor_property("address_y", addr)
    eal.save_loaded_asset(tex)
    return tex


def build_core_material(globs_tex):
    """Translucent molten stream: dense core glows HDR with ParticleColor, thin outer rim cools into dark crust."""
    mat = new_material(FX_DIR, "M_LavaVomitCore", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("used_with_niagara_sprites", True)
    shape, shape_out = sheet_cell(mat, globs_tex, blend=False)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    fade = soft_edge(mat, 12.0, -450, 350)

    emissive = custom(
        mat,
        "LavaCoreColor",
        "float core = pow(saturate(Density), 1.55);\n"
        "float3 crust = float3(0.14, 0.018, 0.004);\n"
        "return lerp(crust, Color, core) * saturate(Density * 1.4);",
        [("Density", shape, shape_out), ("Color", color, "RGB")],
        FLOAT3,
        -250,
        -60,
    )
    opacity = custom(
        mat,
        "LavaCoreOpacity",
        "return saturate(Density * 1.85) * Alpha * DepthFade;",
        [("Density", shape, shape_out), ("Alpha", color, "A"), ("DepthFade", fade, "")],
        FLOAT1,
        -250,
        200,
    )
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    save_material(mat, FX_DIR, "M_LavaVomitCore", MARKER)
    return mat


def build_droplet_material(globs_tex):
    """Additive glowing magma droplets & splashes."""
    mat = new_material(FX_DIR, "M_LavaDroplet", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    shape, shape_out = sheet_cell(mat, globs_tex, blend=False)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, shape, shape_out, color, "A", -450, 0)
    lit = multiply(mat, faded, "", color, "RGB", -300, 0)
    emissive = multiply(mat, lit, "", soft_edge(mat, 8.0, -450, 300), "", -100, 0)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_LavaDroplet", MARKER)
    return mat


def build_smoke_material(smoke_tex):
    """Translucent ash & sulphur vapour rising off the vomit stream."""
    mat = new_material(FX_DIR, "M_LavaSmoke", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("used_with_niagara_sprites", True)
    puff, puff_out = sheet_cell(mat, smoke_tex, blend=False)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, puff, puff_out, color, "A", -450, 0)
    opacity = multiply(mat, faded, "", soft_edge(mat, 25.0, -450, 300), "", -200, 0)
    lib.connect_material_property(color, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    save_material(mat, FX_DIR, "M_LavaSmoke", MARKER)
    return mat


def build_pool_ember_material():
    """Additive procedural ember dot for ambient sparks rising off the floor puddle."""
    mat = new_material(FX_DIR, "M_LavaPoolEmber", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    dot = custom(mat, "EmberDot", "float d = saturate(1 - length(UV * 2 - 1));\nreturn d * d * d;",
                 [("UV", uv, "")], FLOAT1, -800, 0)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -800, 250)
    faded = multiply(mat, dot, "", color, "A", -550, 0)
    lit = multiply(mat, faded, "", color, "RGB", -350, 0)
    lib.connect_material_property(lit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_LavaPoolEmber", MARKER)
    return mat


def build_lava_pool_decal(mask_tex, crust_tex):
    """Deferred decal: churning molten magma puddle with radial grow, cooling basalt crust, and fade-out."""
    mat = new_material(FX_DIR, "M_LavaPool_Decal", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("two_sided", False)

    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1400, -200)
    time = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -1400, 50)
    grow = scalar(mat, "GrowAlpha", 1.0, -1400, 200)
    heat = scalar(mat, "HeatAlpha", 1.0, -1400, 300)
    opacity_param = scalar(mat, "Opacity", 1.0, -1400, 400)
    flow_speed = scalar(mat, "FlowSpeed", 0.05, -1400, 500)
    tile_scale = scalar(mat, "TileScale", 2.2, -1400, 600)

    uv_a = custom(
        mat,
        "FlowUVA",
        "return UV * Scale + float2(T * Speed, T * Speed * 0.65);",
        [("UV", uv, ""), ("T", time, ""), ("Speed", flow_speed, ""), ("Scale", tile_scale, "")],
        FLOAT2,
        -1120,
        0,
    )
    uv_b = custom(
        mat,
        "FlowUVB",
        "return UV * (Scale * 1.37) + float2(-T * Speed * 0.55, T * Speed * 0.8);",
        [("UV", uv, ""), ("T", time, ""), ("Speed", flow_speed, ""), ("Scale", tile_scale, "")],
        FLOAT2,
        -1120,
        220,
    )

    def sample_tex(tex, name, uv_expr, x, y):
        node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("texture", tex)
        node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
        lib.connect_material_expressions(uv_expr, "", node, "UVs")
        return node

    s_mask = sample_tex(mask_tex, "PoolMask", uv, -850, -320)
    s_crust_a = sample_tex(crust_tex, "CrustTileA", uv_a, -850, -40)
    s_crust_b = sample_tex(crust_tex, "CrustTileB", uv_b, -850, 240)

    vein_heat = custom(
        mat,
        "VeinHeat",
        "float dist = saturate(length(UV * 2.0 - 1.0));\n"
        "float crust = max(CrustA, CrustB * 0.85);\n"
        "float centerGlow = 0.22 * (1.0 - dist);\n"
        "return pow(saturate(crust + centerGlow), 1.45) * Heat;",
        [("UV", uv, ""), ("CrustA", s_crust_a, "R"), ("CrustB", s_crust_b, "R"), ("Heat", heat, "")],
        FLOAT1,
        -520,
        60,
    )

    base_color = custom(
        mat,
        "CrustBaseColor",
        "return float3(0.045, 0.036, 0.040);",
        [],
        FLOAT3,
        -260,
        -220,
    )
    emissive = custom(
        mat,
        "LavaPoolEmissive",
        "float3 ember = float3(0.90, 0.14, 0.015);\n"
        "float3 sulphur = float3(3.60, 1.25, 0.16);\n"
        "float3 col = lerp(ember, sulphur, saturate(Vein * 1.25));\n"
        "return col * Vein;",
        [("Vein", vein_heat, "")],
        FLOAT3,
        -260,
        -40,
    )
    rough = custom(
        mat,
        "LavaPoolRoughness",
        "return lerp(0.88, 0.22, saturate(Vein));",
        [("Vein", vein_heat, "")],
        FLOAT1,
        -260,
        140,
    )
    opacity = custom(
        mat,
        "LavaPoolOpacity",
        "float dist = length(UV * 2.0 - 1.0);\n"
        "float edgeR = Grow * 1.15;\n"
        "float growMask = 1.0 - smoothstep(edgeR - 0.28, edgeR + 0.02, dist);\n"
        "return saturate(Mask * 1.7) * growMask * Op;",
        [("UV", uv, ""), ("Mask", s_mask, "R"), ("Grow", grow, ""), ("Op", opacity_param, "")],
        FLOAT1,
        -260,
        320,
    )

    lib.connect_material_property(base_color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    save_material(mat, FX_DIR, "M_LavaPool_Decal", MARKER)
    return mat


def build_vomit_core(material, globs_tex):
    return build_system(FX_DIR, "NS_LavaVomitCore", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(95)}))",
        "FixedBounds": bounds((-80, -220, -340), (620, 220, 160)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.42, 0.64),
            "SpriteSizeDistribution": range2(30, 50),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((1.0, 1.0, 1.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(0, 14),
        },
        "AddVelocity": {
            "VelocityType": "Linear",
            "LinearVelocityDistribution": non_uniform_range_vec3((540, -105, -185), (740, 105, 15)),
        },
        "AccelerationForce": {"AccelerationDistribution": vector3(0, 0, -1150)},
        "Drag": {"DragDistribution": constant(0.35)},
        "CurlNoiseForce": {"NoiseStrength": "45.000000", "NoiseFrequency": "22.000000"},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-110, 110)},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([
            (0.0, 0.55), (0.35, 1.05), (0.85, 1.45), (1.0, 1.6),
        ])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (3.2, 1.45, 0.25, 0.0)),
            (0.10, (3.4, 1.35, 0.20, 1.0)),
            (0.55, (2.2, 0.42, 0.04, 0.95)),
            (0.85, (1.1, 0.14, 0.015, 0.65)),
            (1.0, (0.4, 0.04, 0.005, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "ViewDepth",
    }, globs_tex, args.frames, MARKER, blend=False)


def build_vomit_droplets(material, globs_tex):
    return build_system(FX_DIR, "NS_LavaVomitDroplets", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(70)}))",
        "FixedBounds": bounds((-100, -280, -360), (680, 280, 200)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.35, 0.70),
            "SpriteSizeDistribution": range2(8, 18),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((1.0, 1.0, 1.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(0, 18),
        },
        "AddVelocity": {
            "VelocityType": "Linear",
            "LinearVelocityDistribution": non_uniform_range_vec3((580, -210, -170), (860, 210, 80)),
        },
        "AccelerationForce": {"AccelerationDistribution": vector3(0, 0, -1250)},
        "Drag": {"DragDistribution": constant(0.45)},
        "CurlNoiseForce": {"NoiseStrength": "95.000000", "NoiseFrequency": "30.000000"},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-180, 180)},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([
            (0.0, 0.8), (0.5, 1.0), (1.0, 0.35),
        ])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (5.5, 2.3, 0.4, 0.0)),
            (0.10, (5.2, 1.9, 0.28, 1.0)),
            (0.60, (3.0, 0.55, 0.05, 0.85)),
            (1.0, (1.0, 0.10, 0.01, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, globs_tex, args.frames, MARKER, blend=False)


def build_vomit_smoke(material, smoke_tex):
    return build_system(FX_DIR, "NS_LavaVomitSmoke", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(20)}))",
        "FixedBounds": bounds((-120, -260, -280), (620, 260, 300)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.75, 1.35),
            "SpriteSizeDistribution": range2(42, 72),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((0.20, 0.12, 0.09, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(0, 20),
        },
        "AddVelocity": {
            "VelocityType": "Linear",
            "LinearVelocityDistribution": non_uniform_range_vec3((280, -110, -80), (500, 110, 60)),
        },
        "AccelerationForce": {"AccelerationDistribution": vector3(0, 0, 140)},
        "Drag": {"DragDistribution": constant(1.6)},
        "CurlNoiseForce": {"NoiseStrength": "55.000000", "NoiseFrequency": "20.000000"},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-45, 45)},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([
            (0.0, 0.6), (0.35, 1.25), (1.0, 2.2),
        ])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1.3, 0.75, 0.45, 0.0)),
            (0.18, (1.1, 0.65, 0.45, 0.36)),
            (0.65, (0.55, 0.50, 0.48, 0.22)),
            (1.0, (0.35, 0.35, 0.35, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "ViewDepth",
    }, smoke_tex, args.frames, MARKER, blend=False)


def build_pool_embers(material):
    return build_system(FX_DIR, "NS_LavaPoolEmbers", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(24)}))",
        "FixedBounds": bounds((-180, -180, -20), (180, 180, 220)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.75, 1.5),
            "SpriteSizeDistribution": range2(6, 13),
            "ColorDistribution": color_text((1.0, 1.0, 1.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Cylinder",
            "CylinderHeight": constant(10),
            "CylinderRadius": constant(125),
        },
        "AddVelocity": {
            "VelocityType": "Linear",
            "LinearVelocityDistribution": non_uniform_range_vec3((-25, -25, 45), (25, 25, 105)),
        },
        "AccelerationForce": {"AccelerationDistribution": vector3(0, 0, 35)},
        "Drag": {"DragDistribution": constant(0.7)},
        "CurlNoiseForce": {"NoiseStrength": "45.000000", "NoiseFrequency": "28.000000"},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (5.0, 2.1, 0.3, 0.0)),
            (0.15, (4.8, 1.6, 0.2, 1.0)),
            (0.70, (2.5, 0.4, 0.04, 0.75)),
            (1.0, (0.8, 0.08, 0.01, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, None, args.frames, MARKER)


make_writable(FX_DIR)

globs_tex = import_gray_texture(args.globs_sheet, "T_LavaGlobs", clamp=True)
mask_tex = import_gray_texture(args.pool_mask, "T_LavaPool_Mask", clamp=True)
crust_tex = import_gray_texture(args.crust_tile, "T_LavaCrust_Tile", clamp=False)

smoke_tex = eal.load_asset("/Game/Dungeon/FX/T_SmokePuffs")
if smoke_tex is None:
    smoke_tex = eal.load_asset("/Game/Characters/Weapons/FX/T_SwordSmoke")
if smoke_tex is None:
    raise RuntimeError("missing T_SmokePuffs / T_SwordSmoke for lava smoke")

m_core = build_core_material(globs_tex)
m_drop = build_droplet_material(globs_tex)
m_smoke = build_smoke_material(smoke_tex)
m_ember = build_pool_ember_material()
build_lava_pool_decal(mask_tex, crust_tex)

build_vomit_core(m_core, globs_tex)
build_vomit_droplets(m_drop, globs_tex)
build_vomit_smoke(m_smoke, smoke_tex)
build_pool_embers(m_ember)
