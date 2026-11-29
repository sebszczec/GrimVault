"""Build the Living Essence + Gothic Reliquary Orb assets in /Game/Dungeon/FX/Orbs.

Run headless (editor closed) through the pythonscript commandlet:
  UnrealEditor-Cmd.exe GrimVault.uproject -run=pythonscript -script=.../ue_build_orbs.py -unattended -nosplash -nop4 -stdout -FullStdOutLogOutput

Assets built in /Game/Dungeon/FX/Orbs:
- Static Meshes (from GrimVault/Dungeon/Art/Orbs):
  - SM_OrbCage_Health (slots: Iron, Gold)
  - SM_OrbCage_Mana   (slots: Iron, Gold)
- Core & Cage Materials:
  - M_OrbCore (3D procedural swirling fluid/essence + Fresnel + VertexNormal WPO wobble)
  - MI_OrbCore_Health, MI_OrbCore_Mana
  - M_OrbCage (3D forged-pit iron/gold PBR + grazing Fresnel rim glow from the orb core)
  - MI_OrbCage_Iron_Health, MI_OrbCage_Gold_Health, MI_OrbCage_Iron_Mana, MI_OrbCage_Gold_Mana
- Halo & Floor Sigil Decal:
  - M_OrbGlow (soft additive radial billboard halo)
  - M_OrbGroundDecal (DeferredDecal soft glow pool + slowly rotating segmented gothic rune ring)
- Particle Material & Niagara Systems (FountainLightweight):
  - M_OrbParticle
  - NS_OrbHealth_Ambient (crimson blood droplets drifting downward)
  - NS_OrbMana_Ambient   (ethereal arcane wisps rising upward)
  - NS_OrbHealth_Burst   (pickup burst of crimson blood embers)
  - NS_OrbMana_Burst     (pickup burst of arcane blue sparks)
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fx_niagara import (FLOAT1, asset_tools, bounds, build_system, color_curve, constant, custom, eal, f,  # noqa: E402
                        lib, make_writable, multiply, new_material, range2, save_material, scalar,
                        size_curve, soft_edge, uniform_range, vector3)

FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3

ORB_DIR = "/Game/Dungeon/FX/Orbs"
MARKER = "ORB_BUILD_OK"
PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC_DIR = os.path.join(PROJECT, "Dungeon", "Art", "Orbs")


def vec_param(mat, name, color, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*color))
    return node


def color_text(c):
    return (f"(Values=((R={f(c[0])},G={f(c[1])},B={f(c[2])},A={f(c[3])}),"
            f"(R={f(c[0])},G={f(c[1])},B={f(c[2])},A={f(c[3])})),"
            f"ValuesTimeRange=(X=0.000000,Y=1.000000),Mode=NonUniformConstant)")


def non_uniform_range_vec3(lo, hi):
    return (f"(Min=(X={f(lo[0])},Y={f(lo[1])},Z={f(lo[2])}),"
            f"Max=(X={f(hi[0])},Y={f(hi[1])},Z={f(hi[2])}),"
            f"Mode=NonUniformRange,"
            f"ChannelConstantsAndRanges=({f(lo[0])},{f(lo[1])},{f(lo[2])},{f(hi[0])},{f(hi[1])},{f(hi[2])}))")


def reset_or_create_material(name, domain=unreal.MaterialDomain.MD_SURFACE,
                             blend=unreal.BlendMode.BLEND_OPAQUE,
                             shading=unreal.MaterialShadingModel.MSM_DEFAULT_LIT,
                             two_sided=False):
    path = f"{ORB_DIR}/{name}"
    if eal.does_asset_exist(path):
        mat = eal.load_asset(path)
        lib.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset(name, ORB_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", domain)
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("shading_model", shading)
    mat.set_editor_property("two_sided", two_sided)
    return mat


def get_or_create_mi(name, parent):
    path = f"{ORB_DIR}/{name}"
    if eal.does_asset_exist(path):
        mi = eal.load_asset(path)
    else:
        mi = asset_tools.create_asset(name, ORB_DIR, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(mi, parent)
    return mi


def set_mi_params(mi, vectors=None, scalars=None):
    for k, v in (vectors or {}).items():
        lib.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in (scalars or {}).items():
        lib.set_material_instance_scalar_parameter_value(mi, k, float(v))
    eal.save_loaded_asset(mi)
    unreal.log_warning(f"{MARKER} {mi.get_path_name()}")


def import_cage_mesh(fbx_name, asset_name):
    fbx_path = os.path.join(SRC_DIR, fbx_name)
    if not os.path.isfile(fbx_path):
        raise RuntimeError(f"missing source FBX: {fbx_path}")

    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)

    smd = ui.get_editor_property("static_mesh_import_data")
    smd.set_editor_property("import_mesh_lo_ds", False)
    smd.set_editor_property("combine_meshes", True)
    smd.set_editor_property("auto_generate_collision", False)
    smd.set_editor_property("generate_lightmap_u_vs", False)
    smd.set_editor_property("convert_scene_unit", True)
    smd.set_editor_property("build_nanite", False)

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = ORB_DIR
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.options = ui
    asset_tools.import_asset_tasks([task])

    mesh = eal.load_asset(f"{ORB_DIR}/{asset_name}")
    if mesh is None:
        raise RuntimeError(f"failed to import {fbx_path}")
    box = mesh.get_bounding_box()
    unreal.log_warning(f"{MARKER} {mesh.get_path_name()} bounds min={box.min} max={box.max}")
    return mesh


def build_core_materials():
    """M_OrbCore + MI_OrbCore_Health + MI_OrbCore_Mana."""
    mat = reset_or_create_material("M_OrbCore", unreal.MaterialDomain.MD_SURFACE,
                                   unreal.BlendMode.BLEND_OPAQUE,
                                   unreal.MaterialShadingModel.MSM_DEFAULT_LIT, False)

    world_pos_ps = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1100, -320)
    world_pos_vs = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1100, 420)
    world_pos_vs.set_editor_property(
        "world_position_shader_offset",
        unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS,
    )
    obj_pos = lib.create_material_expression(mat, unreal.MaterialExpressionObjectPositionWS, -1100, -180)
    pixel_normal = lib.create_material_expression(mat, unreal.MaterialExpressionPixelNormalWS, -1100, -40)
    vertex_normal = lib.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1100, 560)
    cam_vec = lib.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -1100, 80)
    time_node = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -1100, 200)

    deep_col = vec_param(mat, "DeepColor", (0.09, 0.005, 0.008, 1.0), -1100, -680)
    mid_col = vec_param(mat, "MidColor", (0.95, 0.035, 0.015, 1.0), -1100, -540)
    rim_col = vec_param(mat, "RimColor", (2.40, 0.18, 0.04, 1.0), -1100, -420)

    swirl_speed = scalar(mat, "SwirlSpeed", -0.55, -800, 120)
    fresnel_pow = scalar(mat, "FresnelPower", 2.3, -800, 220)
    emissive_boost = scalar(mat, "EmissiveBoost", 1.65, -800, 320)
    pulse_amount = scalar(mat, "PulseAmount", 1.0, -800, 420)
    wobble_speed = scalar(mat, "WobbleSpeed", 2.5, -800, 540)
    wobble_amp = scalar(mat, "WobbleAmp", 1.2, -800, 640)
    roughness_param = scalar(mat, "Roughness", 0.10, -450, -300)

    base_tint = multiply(mat, deep_col, "RGB", scalar(mat, "BaseTintScale", 0.12, -800, -760), "", -450, -450)
    spec_const = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -450, -200)
    spec_const.set_editor_property("r", 0.85)

    # 3D procedural fbm evaluated on normalize(WorldPos - ObjectPos) -> zero UV seams from any angle.
    emissive_code = "\n".join([
        "float3 d = normalize(WorldPos - ObjPos);",
        "float ang = d.z * 1.6 + T * SwirlSpeed * 0.7;",
        "float ca = cos(ang), sa = sin(ang);",
        "float3 q = float3(d.x * ca - d.y * sa, d.x * sa + d.y * ca, d.z) * 3.1;",
        "q.z += T * SwirlSpeed;",
        "#define H3(p) frac(sin(dot((p), float3(127.1, 311.7, 74.7))) * 43758.5453)",
        "float3 i0 = floor(q), f0 = frac(q); float3 u0 = f0 * f0 * (3.0 - 2.0 * f0);",
        "float n000 = H3(i0); float n100 = H3(i0 + float3(1,0,0));",
        "float n010 = H3(i0 + float3(0,1,0)); float n110 = H3(i0 + float3(1,1,0));",
        "float n001 = H3(i0 + float3(0,0,1)); float n101 = H3(i0 + float3(1,0,1));",
        "float n011 = H3(i0 + float3(0,1,1)); float n111 = H3(i0 + float3(1,1,1));",
        "float n0 = lerp(lerp(lerp(n000, n100, u0.x), lerp(n010, n110, u0.x), u0.y),",
        "                lerp(lerp(n001, n101, u0.x), lerp(n011, n111, u0.x), u0.y), u0.z);",
        "float3 q1 = q * 2.15 + float3(4.2, -3.1, T * SwirlSpeed * 0.6);",
        "float3 i1 = floor(q1), f1 = frac(q1); float3 u1 = f1 * f1 * (3.0 - 2.0 * f1);",
        "float m000 = H3(i1); float m100 = H3(i1 + float3(1,0,0));",
        "float m010 = H3(i1 + float3(0,1,0)); float m110 = H3(i1 + float3(1,1,0));",
        "float m001 = H3(i1 + float3(0,0,1)); float m101 = H3(i1 + float3(1,0,1));",
        "float m011 = H3(i1 + float3(0,1,1)); float m111 = H3(i1 + float3(1,1,1));",
        "float n1 = lerp(lerp(lerp(m000, m100, u1.x), lerp(m010, m110, u1.x), u1.y),",
        "                lerp(lerp(m001, m101, u1.x), lerp(m011, m111, u1.x), u1.y), u1.z);",
        "#undef H3",
        "float n = n0 * 0.65 + n1 * 0.35;",
        "float vein = smoothstep(0.28, 0.76, n);",
        "float fresnel = pow(1.0 - saturate(dot(normalize(NormalWS), normalize(CamVec))), FresnelPow);",
        "float3 col = lerp(DeepCol.rgb, MidCol.rgb, vein) + RimCol.rgb * fresnel * (0.75 + 0.55 * vein);",
        "return col * EmissiveBoost * PulseAmount;",
    ])
    emissive = custom(mat, "OrbCoreEmissive", emissive_code, [
        ("WorldPos", world_pos_ps, ""),
        ("ObjPos", obj_pos, ""),
        ("NormalWS", pixel_normal, ""),
        ("CamVec", cam_vec, ""),
        ("T", time_node, ""),
        ("DeepCol", deep_col, ""),
        ("MidCol", mid_col, ""),
        ("RimCol", rim_col, ""),
        ("SwirlSpeed", swirl_speed, ""),
        ("FresnelPow", fresnel_pow, ""),
        ("EmissiveBoost", emissive_boost, ""),
        ("PulseAmount", pulse_amount, ""),
    ], FLOAT3, -380, 0)

    # Organic surface wobble using VertexNormalWS + WPT_EXCLUDE_ALL_SHADER_OFFSETS (safe in Vertex Shader).
    wpo_code = "\n".join([
        "float3 d = normalize(WorldPos - ObjPos);",
        "float w = sin(d.x * 4.5 + T * WobbleSpeed) * cos(d.y * 4.5 - T * WobbleSpeed * 0.8) + 0.5 * sin(d.z * 5.2 + T * WobbleSpeed * 1.3);",
        "return normalize(VtxNormal) * (w * WobbleAmp);",
    ])
    wpo = custom(mat, "OrbCoreWPO", wpo_code, [
        ("WorldPos", world_pos_vs, ""),
        ("ObjPos", obj_pos, ""),
        ("VtxNormal", vertex_normal, ""),
        ("T", time_node, ""),
        ("WobbleSpeed", wobble_speed, ""),
        ("WobbleAmp", wobble_amp, ""),
    ], FLOAT3, -380, 380)

    lib.connect_material_property(base_tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(spec_const, "", unreal.MaterialProperty.MP_SPECULAR)
    lib.connect_material_property(roughness_param, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    save_material(mat, ORB_DIR, "M_OrbCore", MARKER)

    mi_health = get_or_create_mi("MI_OrbCore_Health", mat)
    set_mi_params(mi_health, vectors={
        "DeepColor": (0.09, 0.005, 0.008, 1.0),
        "MidColor": (0.95, 0.035, 0.015, 1.0),
        "RimColor": (2.40, 0.18, 0.04, 1.0),
    }, scalars={
        "SwirlSpeed": -0.55,
        "FresnelPower": 2.3,
        "EmissiveBoost": 1.65,
        "PulseAmount": 1.0,
        "WobbleSpeed": 2.8,
        "WobbleAmp": 1.4,
        "Roughness": 0.12,
    })

    mi_mana = get_or_create_mi("MI_OrbCore_Mana", mat)
    set_mi_params(mi_mana, vectors={
        "DeepColor": (0.012, 0.038, 0.14, 1.0),
        "MidColor": (0.14, 0.54, 1.40, 1.0),
        "RimColor": (0.48, 1.25, 2.75, 1.0),
    }, scalars={
        "SwirlSpeed": 0.85,
        "FresnelPower": 2.0,
        "EmissiveBoost": 1.55,
        "PulseAmount": 1.0,
        "WobbleSpeed": 2.1,
        "WobbleAmp": 0.75,
        "Roughness": 0.07,
    })


def build_cage_materials():
    """M_OrbCage + 4 Iron/Gold instances for Health and Mana cages."""
    mat = reset_or_create_material("M_OrbCage", unreal.MaterialDomain.MD_SURFACE,
                                   unreal.BlendMode.BLEND_OPAQUE,
                                   unreal.MaterialShadingModel.MSM_DEFAULT_LIT, False)

    world_pos = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1000, -250)
    obj_pos = lib.create_material_expression(mat, unreal.MaterialExpressionObjectPositionWS, -1000, -110)
    pixel_normal = lib.create_material_expression(mat, unreal.MaterialExpressionPixelNormalWS, -1000, 40)
    cam_vec = lib.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -1000, 170)

    base_col = vec_param(mat, "BaseColor", (0.08, 0.075, 0.08, 1.0), -1000, -520)
    rim_col = vec_param(mat, "RimGlowColor", (0.95, 0.08, 0.025, 1.0), -1000, 320)
    metallic = scalar(mat, "Metallic", 0.92, -650, -60)
    r_min = scalar(mat, "RoughnessMin", 0.40, -1000, -380)
    r_max = scalar(mat, "RoughnessMax", 0.72, -1000, -300)
    rim_strength = scalar(mat, "RimGlowStrength", 0.45, -1000, 460)

    pit_noise = custom(mat, "ForgedPitNoise", "\n".join([
        "float3 p = (WorldPos - ObjPos) * 0.22;",
        "#define H3(c) frac(sin(dot((c), float3(127.1, 311.7, 74.7))) * 43758.5453)",
        "float3 i = floor(p), f = frac(p); float3 u = f * f * (3.0 - 2.0 * f);",
        "float n000 = H3(i); float n100 = H3(i + float3(1,0,0));",
        "float n010 = H3(i + float3(0,1,0)); float n110 = H3(i + float3(1,1,0));",
        "float n001 = H3(i + float3(0,0,1)); float n101 = H3(i + float3(1,0,1));",
        "float n011 = H3(i + float3(0,1,1)); float n111 = H3(i + float3(1,1,1));",
        "#undef H3",
        "return lerp(lerp(lerp(n000, n100, u.x), lerp(n010, n110, u.x), u.y),",
        "            lerp(lerp(n001, n101, u.x), lerp(n011, n111, u.x), u.y), u.z);",
    ]), [("WorldPos", world_pos, ""), ("ObjPos", obj_pos, "")], FLOAT1, -680, -240)

    modulated_base = custom(mat, "ForgedBaseColor",
                            "return BaseCol.rgb * lerp(0.76, 1.18, Pit);",
                            [("BaseCol", base_col, ""), ("Pit", pit_noise, "")], FLOAT3, -380, -400)
    modulated_rough = custom(mat, "ForgedRoughness",
                             "return lerp(RMin, RMax, Pit);",
                             [("RMin", r_min, ""), ("RMax", r_max, ""), ("Pit", pit_noise, "")], FLOAT1, -380, -180)
    rim_emissive = custom(mat, "CageRimGlow",
                          "float f = pow(1.0 - saturate(dot(normalize(NormalWS), normalize(CamVec))), 2.2);\n"
                          "return RimCol.rgb * (f * Strength);",
                          [("NormalWS", pixel_normal, ""), ("CamVec", cam_vec, ""),
                           ("RimCol", rim_col, ""), ("Strength", rim_strength, "")],
                          FLOAT3, -380, 220)

    lib.connect_material_property(modulated_base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(metallic, "", unreal.MaterialProperty.MP_METALLIC)
    lib.connect_material_property(modulated_rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(rim_emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, ORB_DIR, "M_OrbCage", MARKER)

    iron_h = get_or_create_mi("MI_OrbCage_Iron_Health", mat)
    set_mi_params(iron_h, vectors={
        "BaseColor": (0.08, 0.075, 0.08, 1.0),
        "RimGlowColor": (0.95, 0.08, 0.025, 1.0),
    }, scalars={
        "Metallic": 0.92, "RoughnessMin": 0.40, "RoughnessMax": 0.72, "RimGlowStrength": 0.45,
    })

    gold_h = get_or_create_mi("MI_OrbCage_Gold_Health", mat)
    set_mi_params(gold_h, vectors={
        "BaseColor": (0.42, 0.30, 0.11, 1.0),
        "RimGlowColor": (1.10, 0.25, 0.05, 1.0),
    }, scalars={
        "Metallic": 0.95, "RoughnessMin": 0.26, "RoughnessMax": 0.50, "RimGlowStrength": 0.28,
    })

    iron_m = get_or_create_mi("MI_OrbCage_Iron_Mana", mat)
    set_mi_params(iron_m, vectors={
        "BaseColor": (0.065, 0.082, 0.115, 1.0),
        "RimGlowColor": (0.18, 0.55, 1.15, 1.0),
    }, scalars={
        "Metallic": 0.92, "RoughnessMin": 0.36, "RoughnessMax": 0.66, "RimGlowStrength": 0.45,
    })

    gold_m = get_or_create_mi("MI_OrbCage_Gold_Mana", mat)
    set_mi_params(gold_m, vectors={
        "BaseColor": (0.38, 0.29, 0.12, 1.0),
        "RimGlowColor": (0.25, 0.65, 1.20, 1.0),
    }, scalars={
        "Metallic": 0.95, "RoughnessMin": 0.26, "RoughnessMax": 0.50, "RimGlowStrength": 0.28,
    })

    return {
        "health": (iron_h, gold_h),
        "mana": (iron_m, gold_m),
    }


def assign_cage_materials(mesh, iron_mi, gold_mi):
    for slot_name, mi in (("Iron", iron_mi), ("Gold", gold_mi)):
        idx = mesh.get_material_index(slot_name)
        if idx >= 0:
            mesh.set_material(idx, mi)
        else:
            unreal.log_warning(f"{MARKER} warning: slot {slot_name} not found on {mesh.get_name()}")
    eal.save_loaded_asset(mesh)


def build_glow_material():
    """Soft additive radial halo billboard."""
    mat = new_material(ORB_DIR, "M_OrbGlow", unreal.BlendMode.BLEND_ADDITIVE)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    falloff = custom(mat, "OrbGlowFalloff",
                     "float d = saturate(1.0 - length(UV * 2.0 - 1.0));\nreturn d * d * d;",
                     [("UV", uv, "")], FLOAT1, -800, 0)
    color = vec_param(mat, "Color", (0.88, 0.09, 0.04, 1.0), -800, 200)
    tinted = multiply(mat, falloff, "", color, "RGB", -550, 0)
    strong = multiply(mat, tinted, "", scalar(mat, "GlowStrength", 0.24, -800, 400), "", -400, 0)
    lit = multiply(mat, strong, "", scalar(mat, "Brightness", 1.0, -800, 500), "", -250, 0)
    emissive = multiply(mat, lit, "", soft_edge(mat, 18.0, -400, 300), "", -100, 0)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, ORB_DIR, "M_OrbGlow", MARKER)


def build_ground_decal():
    """DeferredDecal: soft floor glow pool + slowly rotating weathered gothic segmented rune ring."""
    mat = reset_or_create_material("M_OrbGroundDecal", unreal.MaterialDomain.MD_DEFERRED_DECAL,
                                   unreal.BlendMode.BLEND_TRANSLUCENT,
                                   unreal.MaterialShadingModel.MSM_DEFAULT_LIT, False)

    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 0)
    time_node = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -1100, 140)
    color = vec_param(mat, "Color", (0.88, 0.09, 0.04, 1.0), -850, -280)
    pulse = scalar(mat, "Pulse", 1.0, -850, 220)
    opacity_param = scalar(mat, "Opacity", 0.72, -850, 340)
    spin_speed = scalar(mat, "SpinSpeed", 0.35, -850, 460)

    base_const = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -350, -320)
    base_const.set_editor_property("constant", unreal.LinearColor(0.02, 0.02, 0.025, 1.0))
    rough_const = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -350, 260)
    rough_const.set_editor_property("r", 0.85)

    mask_code = "\n".join([
        "float2 p = UV * 2.0 - 1.0;",
        "float r = length(p);",
        "float core = pow(saturate(1.0 - r), 2.4) * 0.55;",
        "float ang = atan2(p.y, p.x) + T * SpinSpeed;",
        "float notch = smoothstep(-0.15, 0.35, sin(ang * 8.0)) * smoothstep(0.0, 0.5, cos(ang * 4.0 + 0.6) + 0.55);",
        "float2 q = p * 5.0 + float2(1.7, -2.3);",
        "float2 i = floor(q), f = frac(q); float2 u = f * f * (3.0 - 2.0 * f);",
        "#define H(c) frac(sin(dot((c), float2(127.1, 311.7))) * 43758.5453)",
        "float noise = lerp(lerp(H(i), H(i + float2(1,0)), u.x), lerp(H(i + float2(0,1)), H(i + 1), u.x), u.y);",
        "#undef H",
        "float ringBand = smoothstep(0.60, 0.68, r) * (1.0 - smoothstep(0.73, 0.82, r));",
        "float ring = ringBand * notch * lerp(0.55, 1.15, noise);",
        "return saturate(core + ring * 0.65);",
    ])
    pattern = custom(mat, "GroundSigilMask", mask_code, [
        ("UV", uv, ""), ("T", time_node, ""), ("SpinSpeed", spin_speed, ""),
    ], FLOAT1, -600, 0)

    emissive = custom(mat, "GroundSigilEmissive",
                      "return Col.rgb * Mask * Pulse * 1.35;",
                      [("Col", color, ""), ("Mask", pattern, ""), ("Pulse", pulse, "")],
                      FLOAT3, -320, -80)
    opacity = custom(mat, "GroundSigilOpacity",
                     "return saturate(Mask * Op * Pulse);",
                     [("Mask", pattern, ""), ("Op", opacity_param, ""), ("Pulse", pulse, "")],
                     FLOAT1, -320, 110)

    lib.connect_material_property(base_const, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(rough_const, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    save_material(mat, ORB_DIR, "M_OrbGroundDecal", MARKER)


def build_particle_material():
    """Additive soft radiant mote/droplet material for orb Niagara systems."""
    mat = new_material(ORB_DIR, "M_OrbParticle", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    dot = custom(mat, "OrbMoteDot",
                 "float d = saturate(1.0 - length(UV * 2.0 - 1.0));\nreturn d * d * d;",
                 [("UV", uv, "")], FLOAT1, -800, 0)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -800, 250)
    faded = multiply(mat, dot, "", color, "A", -550, 0)
    lit = multiply(mat, faded, "", color, "RGB", -350, 0)
    emissive = multiply(mat, lit, "", soft_edge(mat, 10.0, -550, 300), "", -150, 0)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, ORB_DIR, "M_OrbParticle", MARKER)
    return mat


def build_niagara_systems(part_mat):
    mat_ref = f"/Script/Engine.Material'{part_mat.get_path_name()}'"

    # 1. Health Ambient: heavy crimson blood droplets drifting downward
    build_system(ORB_DIR, "NS_OrbHealth_Ambient", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(12)}))",
        "FixedBounds": bounds((-65, -65, -90), (65, 65, 65)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.65, 1.15),
            "SpriteSizeDistribution": range2(7, 13),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((1.0, 1.0, 1.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(16, 24),
        },
        "AddVelocity": {
            "VelocityType": "Linear",
            "LinearVelocityDistribution": non_uniform_range_vec3((-18, -18, -32), (18, 18, -8)),
        },
        "AccelerationForce": {"AccelerationDistribution": vector3(0, 0, -25)},
        "Drag": {"DragDistribution": constant(0.5)},
        "CurlNoiseForce": {"NoiseStrength": "26.000000", "NoiseFrequency": "45.000000"},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.4), (0.2, 1.0), (1.0, 0.15)])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1.6, 0.06, 0.02, 0.0)),
            (0.18, (2.2, 0.14, 0.035, 0.95)),
            (0.7, (0.9, 0.03, 0.01, 0.55)),
            (1.0, (0.2, 0.005, 0.005, 0.0)),
        ])},
    }, {
        "Material": mat_ref,
        "bCastShadows": "False",
        "SortMode": "None",
    }, None, 1, MARKER)

    # 2. Mana Ambient: buoyant ethereal arcane wisps rising upward
    build_system(ORB_DIR, "NS_OrbMana_Ambient", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(14)}))",
        "FixedBounds": bounds((-65, -65, -65), (65, 65, 110)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.75, 1.30),
            "SpriteSizeDistribution": range2(6, 12),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((1.0, 1.0, 1.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(14, 22),
        },
        "AddVelocity": {
            "VelocityType": "Linear",
            "LinearVelocityDistribution": non_uniform_range_vec3((-18, -18, 18), (18, 18, 52)),
        },
        "AccelerationForce": {"AccelerationDistribution": vector3(0, 0, 20)},
        "Drag": {"DragDistribution": constant(0.6)},
        "CurlNoiseForce": {"NoiseStrength": "38.000000", "NoiseFrequency": "35.000000"},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.35), (0.25, 1.0), (1.0, 0.1)])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (0.3, 0.75, 2.2, 0.0)),
            (0.18, (0.55, 1.25, 2.8, 0.95)),
            (0.7, (0.18, 0.5, 1.6, 0.5)),
            (1.0, (0.05, 0.15, 0.5, 0.0)),
        ])},
    }, {
        "Material": mat_ref,
        "bCastShadows": "False",
        "SortMode": "None",
    }, None, 1, MARKER)

    # 3. Health Pickup Burst
    build_system(ORB_DIR, "NS_OrbHealth_Burst", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(260)}))",
        "FixedBounds": bounds((-160, -160, -100), (160, 160, 190)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.30, 0.55),
            "SpriteSizeDistribution": range2(9, 17),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((1.0, 1.0, 1.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(0, 14),
        },
        "AddVelocity": {
            "VelocityType": "Linear",
            "LinearVelocityDistribution": non_uniform_range_vec3((-170, -170, 30), (170, 170, 210)),
        },
        "AccelerationForce": {"AccelerationDistribution": vector3(0, 0, -280)},
        "Drag": {"DragDistribution": constant(1.8)},
        "CurlNoiseForce": {"NoiseStrength": "60.000000", "NoiseFrequency": "30.000000"},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.8), (0.35, 1.0), (1.0, 0.1)])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (3.5, 0.35, 0.08, 0.0)),
            (0.12, (3.2, 0.22, 0.05, 1.0)),
            (0.65, (1.2, 0.04, 0.01, 0.6)),
            (1.0, (0.2, 0.005, 0.005, 0.0)),
        ])},
    }, {
        "Material": mat_ref,
        "bCastShadows": "False",
        "SortMode": "None",
    }, None, 1, MARKER)

    # 4. Mana Pickup Burst
    build_system(ORB_DIR, "NS_OrbMana_Burst", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(260)}))",
        "FixedBounds": bounds((-160, -160, -100), (160, 160, 200)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.35, 0.60),
            "SpriteSizeDistribution": range2(8, 16),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((1.0, 1.0, 1.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(0, 14),
        },
        "AddVelocity": {
            "VelocityType": "Linear",
            "LinearVelocityDistribution": non_uniform_range_vec3((-165, -165, 50), (165, 165, 230)),
        },
        "AccelerationForce": {"AccelerationDistribution": vector3(0, 0, 40)},
        "Drag": {"DragDistribution": constant(2.0)},
        "CurlNoiseForce": {"NoiseStrength": "75.000000", "NoiseFrequency": "28.000000"},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.75), (0.35, 1.0), (1.0, 0.1)])},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (0.9, 1.8, 3.6, 0.0)),
            (0.12, (0.65, 1.5, 3.4, 1.0)),
            (0.65, (0.2, 0.6, 1.8, 0.6)),
            (1.0, (0.05, 0.15, 0.5, 0.0)),
        ])},
    }, {
        "Material": mat_ref,
        "bCastShadows": "False",
        "SortMode": "None",
    }, None, 1, MARKER)


def main():
    make_writable(ORB_DIR)

    mesh_health = import_cage_mesh("SM_OrbCage_Health.fbx", "SM_OrbCage_Health")
    mesh_mana = import_cage_mesh("SM_OrbCage_Mana.fbx", "SM_OrbCage_Mana")

    build_core_materials()
    cage_mis = build_cage_materials()
    assign_cage_materials(mesh_health, *cage_mis["health"])
    assign_cage_materials(mesh_mana, *cage_mis["mana"])

    build_glow_material()
    build_ground_decal()
    part_mat = build_particle_material()
    build_niagara_systems(part_mat)

    unreal.log_warning(f"{MARKER} ALL_DONE")


if __name__ == "__main__":
    main()
