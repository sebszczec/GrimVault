"""Build Elemental Strike VFX and UI icon assets for GrimVault.

Run headless (editor closed) through the pythonscript commandlet:
  UnrealEditor-Cmd.exe GrimVault.uproject -run=pythonscript -script=.../ue_build_elemental_strike.py -unattended -nosplash -nop4 -stdout -FullStdOutLogOutput

Assets built:
- /Game/Characters/Weapons/FX/M_ElementalStrikeWave (additive unlit expanding lightning crescent shader)
- /Game/Characters/Weapons/FX/NS_ElementalWaveArcs (crackling lightning arcs along the wave front)
- /Game/Characters/Weapons/FX/NS_ElementalWaveSparks (electric sparks flying off the wave front)
- /Game/Characters/Weapons/FX/NS_ElementalWaveImpact (one-shot burst when an enemy is hit)
- /Game/UI/Textures/T_UI_Skill_ElementalStrike (imported from Dungeon/Art/UI/T_UI_Skill_ElementalStrike.png)
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fx_niagara import (FLOAT1, PROJECT, asset_tools, bounds, build_system, color_curve, constant, custom, eal,  # noqa: E402
                        f, lib, make_writable, new_material, range2, save_material, scalar, size_curve, soft_edge,
                        uniform_range)

FLOAT2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
FLOAT4 = unreal.CustomMaterialOutputType.CMOT_FLOAT4

FX_DIR = "/Game/Characters/Weapons/FX"
UI_DIR = "/Game/UI/Textures"
MARKER = "ELEMENTAL_BUILD_OK"
ICON_REL_PATH = os.path.join("Dungeon", "Art", "UI", "T_UI_Skill_ElementalStrike.png")


def vec_param(mat, name, value, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*value))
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


def build_wave_material(arcs_tex):
    """Additive unlit forward-expanding cone lightning wave driven by world-space polar coordinates."""
    mat = new_material(FX_DIR, "M_ElementalStrikeWave", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("two_sided", True)

    world_pos = lib.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1450, -240)
    origin = vec_param(mat, "WaveOrigin", (0.0, 0.0, 0.0, 0.0), -1450, -40)
    forward = vec_param(mat, "WaveForward", (1.0, 0.0, 0.0, 0.0), -1450, 140)
    max_radius = scalar(mat, "MaxRadius", 920.0, -1450, 320)
    half_angle = scalar(mat, "HalfAngleRad", 0.785398, -1450, 420)
    progress = scalar(mat, "WaveProgress", 0.45, -1450, 520)
    opacity = scalar(mat, "Opacity", 1.0, -700, 520)
    time_node = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -1450, 620)
    fade = soft_edge(mat, 10.0, -700, 620)

    # IMPORTANT: HLSL D3D SM6 smoothstep(lo, hi, x) requires lo < hi; descending ramps use 1.0 - smoothstep(lo, hi, x).
    # Returns (ang01, rInBand, totalMask, core)
    cone_code = "\n".join([
        "float2 d = WorldPos.xy - Origin.xy;",
        "float dist = length(d);",
        "float2 fwd = normalize(Forward.xy + float2(1e-5, 0.0));",
        "float2 right = float2(-fwd.y, fwd.x);",
        "float2 dir = d / max(dist, 1e-4);",
        "float ang = atan2(dot(dir, right), dot(dir, fwd));",
        "float angFrac = abs(ang) / max(HalfAngleRad, 0.1);",
        "float ang01 = ang / max(HalfAngleRad, 0.1) * 0.5 + 0.5;",
        "float prog = saturate(Progress);",
        "float frontR = lerp(60.0, MaxRadius, prog);",
        "float wakeLen = lerp(180.0, 440.0, prog);",
        "float jitter = sin(ang * 14.0 + Time * 28.0) * 14.0 + sin(ang * 31.0 - Time * 41.0) * 8.0;",
        "float dr = dist - (frontR + jitter);",
        "float angMask = 1.0 - smoothstep(0.76, 1.02, angFrac);",
        "float frontOut = 1.0 - smoothstep(10.0, 65.0, dr);",
        "float wakeIn = smoothstep(-wakeLen, -15.0, dr);",
        "float wakeMask = angMask * frontOut * wakeIn;",
        "float frontArc = exp(-abs(dr) / 26.0) * angMask;",
        "float ripple = exp(-abs(dr + wakeLen * 0.34) / 22.0) * angMask * 0.55;",
        "float edgeRail = smoothstep(0.68, 0.86, angFrac) * (1.0 - smoothstep(0.92, 1.04, angFrac)) * frontOut * smoothstep(35.0, 120.0, dist) * wakeIn * 0.45;",
        "float core = saturate(frontArc + ripple * 0.65);",
        "float totalMask = saturate(wakeMask * 0.55 + frontArc + ripple + edgeRail);",
        "float rInBand = clamp((dist - (frontR - wakeLen)) / max(wakeLen + 65.0, 1.0), 0.03, 0.97);",
        "return float4(clamp(ang01, 0.03, 0.97), rInBand, totalMask, core);",
    ])
    cone = custom(mat, "WaveConeData", cone_code, [
        ("WorldPos", world_pos, ""),
        ("Origin", origin, ""),
        ("Forward", forward, ""),
        ("MaxRadius", max_radius, ""),
        ("HalfAngleRad", half_angle, ""),
        ("Progress", progress, ""),
        ("Time", time_node, ""),
    ], FLOAT4, -1080, 60)

    # Tangential UV sweeping across the crescent arc (horiz bolts stretched around the arc)
    tan_uv_code = "\n".join([
        "float cell = fmod(floor(Time * 22.0), 16.0);",
        "float cx = fmod(cell, 4.0);",
        "float cy = floor(cell * 0.25);",
        "float u = clamp(frac(Cone.x * 2.2 + Time * 0.25), 0.04, 0.96);",
        "float v = clamp(Cone.y, 0.04, 0.96);",
        "return (float2(cx, cy) + float2(u, v)) * 0.25;",
    ])
    tan_uv = custom(mat, "WaveTangentialUV", tan_uv_code, [("Cone", cone, ""), ("Time", time_node, "")], FLOAT2, -820, -140)

    # Radial UV streaming outward forward from the hero along the cone
    rad_uv_code = "\n".join([
        "float cell = fmod(floor(Time * 20.0) + 7.0, 16.0);",
        "float cx = fmod(cell, 4.0);",
        "float cy = floor(cell * 0.25);",
        "float u = clamp(frac(1.0 - Cone.y + Time * 0.6), 0.04, 0.96);",
        "float v = clamp(frac(Cone.x * 3.0), 0.04, 0.96);",
        "return (float2(cx, cy) + float2(u, v)) * 0.25;",
    ])
    rad_uv = custom(mat, "WaveRadialUV", rad_uv_code, [("Cone", cone, ""), ("Time", time_node, "")], FLOAT2, -820, 100)

    def sample_arcs(param_name, uv_expr, y_pos):
        node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -560, y_pos)
        node.set_editor_property("parameter_name", param_name)
        node.set_editor_property("texture", arcs_tex)
        node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
        lib.connect_material_expressions(uv_expr, "", node, "UVs")
        return node

    arc_tan = sample_arcs("LightningSheetTan", tan_uv, -180)
    arc_rad = sample_arcs("LightningSheetRad", rad_uv, 80)

    emissive_code = "\n".join([
        "float bolts = max(ArcTan, ArcRad * 0.90);",
        "float mask = Cone.z;",
        "float core = Cone.w;",
        "float3 deepBlue = float3(0.25, 0.85, 3.80);",
        "float3 electricCyan = float3(0.95, 3.20, 7.50);",
        "float3 whiteHot = float3(5.50, 8.20, 12.00);",
        "float energy = saturate(bolts * 1.65 + core * 0.70) * mask;",
        "float3 col = lerp(deepBlue, electricCyan, saturate(energy * 1.15));",
        "col = lerp(col, whiteHot, pow(saturate(bolts * core * 1.9 + core * 0.40), 1.35));",
        "return col * energy * Opacity * DepthFade;",
    ])
    emissive = custom(mat, "WaveEmissive", emissive_code, [
        ("ArcTan", arc_tan, "R"),
        ("ArcRad", arc_rad, "R"),
        ("Cone", cone, ""),
        ("Opacity", opacity, ""),
        ("DepthFade", fade, ""),
    ], FLOAT3, -240, 60)

    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, FX_DIR, "M_ElementalStrikeWave", MARKER)
    return mat


def build_wave_niagara(arcs_tex, arc_mat, spark_mat):
    arc_mat_ref = f"/Script/Engine.Material'{arc_mat.get_path_name()}'"
    spark_mat_ref = f"/Script/Engine.Material'{spark_mat.get_path_name()}'"

    # 1. Crackling lightning arcs along the expanding cone front
    build_system(FX_DIR, "NS_ElementalWaveArcs", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(95)}))",
        "FixedBounds": bounds((-320, -320, -160), (320, 320, 160)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.09, 0.18),
            "SpriteSizeDistribution": range2(80, 155),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((2.6, 4.8, 8.5, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(12, 75),
        },
        "AddVelocity": {
            "VelocityType": "Linear",
            "LinearVelocityDistribution": non_uniform_range_vec3((95, -130, -30), (280, 130, 50)),
        },
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1.4, 1.4, 1.4, 1.0)),
            (0.45, (1.0, 1.0, 1.0, 0.9)),
            (1.0, (0.4, 0.6, 1.0, 0.0)),
        ])},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.85), (1.0, 1.25)])},
    }, {
        "Material": arc_mat_ref,
        "bCastShadows": "False",
        "SortMode": "None",
    }, arcs_tex, 4, MARKER, blend=False)

    # 2. Electric sparks flying off the wave front
    build_system(FX_DIR, "NS_ElementalWaveSparks", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(65)}))",
        "FixedBounds": bounds((-320, -320, -180), (320, 320, 180)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.18, 0.38),
            "SpriteSizeDistribution": range2(6, 13),
            "ColorDistribution": color_text((3.5, 6.2, 10.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(8, 70),
        },
        "AddVelocity": {
            "VelocityType": "Linear",
            "LinearVelocityDistribution": non_uniform_range_vec3((120, -240, -40), (420, 240, 140)),
        },
        "Drag": {"DragDistribution": constant(4.5)},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1.2, 1.2, 1.2, 1.0)),
            (0.55, (0.7, 0.85, 1.0, 0.8)),
            (1.0, (0.3, 0.5, 1.0, 0.0)),
        ])},
    }, {
        "Material": spark_mat_ref,
        "bCastShadows": "False",
        "SortMode": "None",
    }, None, 1, MARKER)

    # 3. One-shot impact burst on struck enemies
    build_system(FX_DIR, "NS_ElementalWaveImpact", {
        "SpawnInfos": f"((Type=Burst,Amount={constant(12)}))",
        "EmitterState": f"(LoopBehavior=Once,LoopCount=1,LoopDuration={constant(0.25)})",
        "FixedBounds": bounds((-220, -220, -160), (220, 220, 220)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.08, 0.20),
            "SpriteSizeDistribution": range2(55, 115),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": color_text((3.2, 5.5, 9.0, 1.0)),
        },
        "ShapeLocation": {
            "ShapePrimitive": "Sphere",
            "SphereRadius": uniform_range(5, 45),
        },
        "AddVelocity": {
            "VelocityType": "FromPoint",
            "PointVelocityDistribution": uniform_range(90, 260),
        },
        "Drag": {"DragDistribution": constant(5.0)},
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1.5, 1.5, 1.5, 1.0)),
            (0.4, (1.0, 1.0, 1.0, 0.9)),
            (1.0, (0.4, 0.6, 1.0, 0.0)),
        ])},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.75), (1.0, 1.3)])},
    }, {
        "Material": arc_mat_ref,
        "bCastShadows": "False",
        "SortMode": "None",
    }, arcs_tex, 4, MARKER, blend=False)


def import_skill_icon():
    full_path = os.path.join(PROJECT, ICON_REL_PATH)
    if not os.path.isfile(full_path):
        raise RuntimeError(f"missing skill icon PNG: {full_path}")

    task = unreal.AssetImportTask()
    task.filename = full_path
    task.destination_path = UI_DIR
    task.destination_name = "T_UI_Skill_ElementalStrike"
    task.automated = True
    task.replace_existing = True
    task.save = True
    asset_tools.import_asset_tasks([task])

    tex = eal.load_asset(f"{UI_DIR}/T_UI_Skill_ElementalStrike")
    if tex is None:
        raise RuntimeError(f"failed to import icon: {full_path}")
    tex.set_editor_property("srgb", True)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("never_stream", True)
    eal.save_loaded_asset(tex)
    unreal.log_warning(f"{MARKER} {UI_DIR}/T_UI_Skill_ElementalStrike.T_UI_Skill_ElementalStrike")
    return tex


def main():
    make_writable(FX_DIR)
    make_writable(UI_DIR)

    arcs_tex = eal.load_asset(f"{FX_DIR}/T_LightningArcs")
    arc_mat = eal.load_asset(f"{FX_DIR}/M_LightningArc")
    spark_mat = eal.load_asset(f"{FX_DIR}/M_ElectricSpark")
    if not arcs_tex or not arc_mat or not spark_mat:
        raise RuntimeError("Missing T_LightningArcs, M_LightningArc, or M_ElectricSpark in /Game/Characters/Weapons/FX")

    build_wave_material(arcs_tex)
    build_wave_niagara(arcs_tex, arc_mat, spark_mat)
    import_skill_icon()


if __name__ == "__main__":
    main()
