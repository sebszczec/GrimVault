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
import stat
import sys

import unreal

parser = argparse.ArgumentParser()
parser.add_argument("--fire-sheet", default="Dungeon/Art/FX/T_FirePuffs.png", help="relative to the project folder")
parser.add_argument("--smoke-sheet", default="Dungeon/Art/FX/T_SmokePuffs.png", help="relative to the project folder")
parser.add_argument("--frames", type=int, default=4, help="cells per row and column of each sheet")
parser.add_argument("--scale", type=float, default=2.0, help="flame and smoke size, matching AGrimVaultTorch::Scale")
args = parser.parse_args(sys.argv[1:])

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
FX_DIR = "/Game/Dungeon/FX"
S = args.scale
TEMPLATE = "/Niagara/DefaultAssets/Templates/Systems/FountainLightweight"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.GrimVaultEditorTools
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1


def make_writable():
    """.uasset files are LFS "lockable", so git checks them out read-only until locked; with no lock
    server that flag only blocks saving, so clear it on the assets this script rebuilds."""
    folder = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()), "Dungeon", "FX")
    for name in os.listdir(folder) if os.path.isdir(folder) else []:
        path = os.path.join(folder, name)
        os.chmod(path, os.stat(path).st_mode | stat.S_IWRITE)


# --- Materials -------------------------------------------------------------------------------------

def new_material(name, blend):
    path = f"{FX_DIR}/{name}"
    if eal.does_asset_exist(path):
        mat = eal.load_asset(path)
        lib.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset(name, FX_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    return mat


def scalar(mat, param, value, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", param)
    node.set_editor_property("default_value", value)
    return node


def custom(mat, desc, code, inputs, output_type, x, y):
    """HLSL Custom node; `inputs` is a list of (pin name, source expression, source output)."""
    node = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("description", desc)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", output_type)
    pins = []
    for name, _, _ in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    node.set_editor_property("inputs", pins)
    for name, src, out in inputs:
        if not lib.connect_material_expressions(src, out, node, name):
            raise RuntimeError(f"{desc}: pin not connected: {name}")
    return node


def multiply(mat, a, a_out, b, b_out, x, y):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, x, y)
    lib.connect_material_expressions(a, a_out, node, "A")
    lib.connect_material_expressions(b, b_out, node, "B")
    return node


def soft_edge(mat, distance, x, y):
    """1 away from geometry, fading to 0 where the sprite cuts into a wall or floor."""
    node = lib.create_material_expression(mat, unreal.MaterialExpressionDepthFade, x, y)
    node.set_editor_property("fade_distance_default", distance)
    return node


def save_material(mat, name):
    lib.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log_warning(f"FIRE_BUILD_OK {FX_DIR}/{name}.{name}")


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


def import_sheet(path, name):
    """Imports the sheet as FX_DIR/name, or returns None when the file does not exist."""
    full = os.path.join(PROJECT, path)
    if not os.path.isfile(full):
        unreal.log_warning(f"FIRE_BUILD_OK no sheet at {path}; using the procedural puff")
        return None
    task = unreal.AssetImportTask()
    task.filename = full
    task.destination_path = FX_DIR
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    asset_tools.import_asset_tasks([task])
    tex = eal.load_asset(f"{FX_DIR}/{name}")
    if tex is None:
        raise RuntimeError(f"import failed: {full}")
    # Brightness is density, not colour; the particle colours it.
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
    # Torches spawn at runtime, so streamed mips would start blurry.
    tex.set_editor_property("never_stream", True)
    eal.save_loaded_asset(tex)
    unreal.log_warning(f"FIRE_BUILD_OK {FX_DIR}/{name}.{name}")
    return tex


def particle_shape(mat, sheet, scale, speed, cut):
    """The particle's density 0..1: the sheet cell the particle shows (blending into the next), or
    the procedural puff."""
    if sheet is None:
        return particle_puff(mat, scale, speed, cut), ""
    node = lib.create_material_expression(mat, unreal.MaterialExpressionParticleSubUV, -700, 0)
    node.set_editor_property("texture", sheet)
    node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    return node, "R"


def build_fire_material(sheet):
    """Additive: emissive = particle colour x its alpha x shape. Colours above 1 make the core glow."""
    mat = new_material("M_FireParticle", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_niagara_sprites", True)
    puff, puff_out = particle_shape(mat, sheet, 3.0, 1.5, 0.45)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, puff, puff_out, color, "A", -450, 0)
    lit = multiply(mat, faded, "", color, "RGB", -300, 0)
    emissive = multiply(mat, lit, "", soft_edge(mat, 10.0, -450, 300), "", -100, 0)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, "M_FireParticle")
    return mat


def build_smoke_material(sheet):
    """Translucent: colour from the particle, opacity = its alpha x puff, faded near geometry."""
    mat = new_material("M_SmokeParticle", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("used_with_niagara_sprites", True)
    puff, puff_out = particle_shape(mat, sheet, 2.0, 0.4, 0.2)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -700, 250)
    faded = multiply(mat, puff, puff_out, color, "A", -450, 0)
    opacity = multiply(mat, faded, "", soft_edge(mat, 30.0, -450, 300), "", -200, 0)
    lib.connect_material_property(color, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    save_material(mat, "M_SmokeParticle")
    return mat


def build_glow():
    mat = new_material("M_TorchGlow", unreal.BlendMode.BLEND_ADDITIVE)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    falloff = custom(mat, "GlowFalloff", "float d = saturate(1 - length(UV * 2 - 1));\nreturn d * d * d;",
                     [("UV", uv, "")], FLOAT1, -800, 0)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -800, 200)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1.0, 0.3, 0.06, 1.0))
    tinted = multiply(mat, falloff, "", color, "", -550, 0)
    strong = multiply(mat, tinted, "", scalar(mat, "GlowStrength", 0.3, -800, 400), "", -400, 0)
    lit = multiply(mat, strong, "", scalar(mat, "Brightness", 1.0, -800, 500), "", -250, 0)
    emissive = multiply(mat, lit, "", soft_edge(mat, 15.0, -400, 300), "", -100, 0)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(mat, "M_TorchGlow")


# --- Distribution text (the details panel's Copy format) ------------------------------------------

def f(v):
    return f"{float(v):.6f}"


def constant(v):
    return f"(Min={f(v)},Max={f(v)},Mode=UniformConstant,ChannelConstantsAndRanges=({f(v)}))"


def uniform_range(lo, hi):
    return f"(Min={f(lo)},Max={f(hi)},Mode=UniformRange,ChannelConstantsAndRanges=({f(lo)},{f(hi)}))"


def range2(lo, hi):
    """Vector2 with both channels drawn together (square sprites)."""
    return (f"(Min=(X={f(lo)},Y={f(lo)}),Max=(X={f(hi)},Y={f(hi)}),Mode=UniformRange,"
            f"ChannelConstantsAndRanges=({f(lo)},{f(hi)}))")


def vector3(x, y, z):
    return (f"(Min=(X={f(x)},Y={f(y)},Z={f(z)}),Max=(X={f(x)},Y={f(y)},Z={f(z)}),Mode=NonUniformConstant,"
            f"ChannelConstantsAndRanges=({f(x)},{f(y)},{f(z)}))")


def sample(keys, t):
    """Linear interpolation through (time, value) keys."""
    for (t0, v0), (t1, v1) in zip(keys, keys[1:]):
        if t <= t1:
            a = 0.0 if t1 == t0 else (t - t0) / (t1 - t0)
            return v0 + (v1 - v0) * a
    return keys[-1][1]


def curve_text(keys):
    return "(Keys=(" + ",".join(f"(Time={f(t)},Value={f(v)})" for t, v in keys) + "))"


def curve(channels, fmt, samples=16):
    """A curve over the particle's normalized age, one key list per channel; the editor keeps the
    keys, the runtime reads the sampled Values, so both are written."""
    values = []
    for i in range(samples):
        t = i / (samples - 1)
        values.append(fmt([sample(keys, t) for keys in channels]))
    return (f"(Values=({','.join(values)}),ValuesTimeRange=(X=0.000000,Y=1.000000),Mode=NonUniformCurve,"
            f"ChannelCurves=({','.join(curve_text(k) for k in channels)}),MaxLutSampleCount=128)")


def color_curve(keys):
    """keys: [(time, (r, g, b, a))]."""
    channels = [[(t, c[i]) for t, c in keys] for i in range(4)]
    return curve(channels, lambda v: f"(R={f(v[0])},G={f(v[1])},B={f(v[2])},A={f(v[3])})")


def size_curve(width, height=None):
    """Keys [(time, scale)] for width and height; height defaults to width."""
    return curve([width, height or width], lambda v: f"(X={f(v[0])},Y={f(v[1])})")


def bounds(lo, hi):
    return (f"(Min=(X={f(lo[0])},Y={f(lo[1])},Z={f(lo[2])}),Max=(X={f(hi[0])},Y={f(hi[1])},Z={f(hi[2])}),"
            "IsValid=True)")


# --- Niagara systems -------------------------------------------------------------------------------

def set_props(obj, props):
    for name, text in props.items():
        if not tools.set_property_text(obj, name, text):
            raise RuntimeError(f"{obj.get_name()}.{name}: could not set {text[:200]}")
        unreal.log(f"{obj.get_class().get_name()}.{name} = {tools.get_property_text(obj, name)[:300]}")


def sheet_settings(sheet, modules, renderer_props):
    """With a sheet: the renderer cuts it into cells and SubUVAnimation gives each particle a random one."""
    if sheet is None:
        return
    n = args.frames
    renderer_props["SubImageSize"] = f"(X={f(n)},Y={f(n)})"
    renderer_props["bSubImageBlend"] = "True"
    modules["SubUVAnimation"] = {
        "NumFrames": str(n * n),
        "AnimationMode": "Random",
        "RandomChangeInterval": "10.000000",
    }


def build_system(name, emitter_props, modules, renderer_props, sheet):
    """Sets the one lightweight emitter of FX_DIR/name, copying the template first if it is missing.

    modules maps a module class suffix (InitializeParticle, AddVelocity, ...) to its properties.
    Modules not listed are switched off, so only what is set here runs. An existing system is updated
    in place (a delete and copy under the same name fails within one run), so a property dropped from
    this script keeps its last value until the asset is deleted."""
    sheet_settings(sheet, modules, renderer_props)
    path = f"{FX_DIR}/{name}"
    if eal.does_asset_exist(path):
        system = eal.load_asset(path)
    else:
        # Engine plugin content is not in the commandlet's asset registry, so copy the loaded object.
        system = asset_tools.duplicate_asset(name, FX_DIR, unreal.load_asset(TEMPLATE))
    if system is None:
        raise RuntimeError(f"could not copy {TEMPLATE}")

    inner = tools.get_inner_objects(system)
    emitter = next(o for o in inner if o.get_class().get_name() == "NiagaraStatelessEmitter")
    set_props(emitter, emitter_props)
    always_on = {"SolveVelocitiesAndForces"}
    for obj in inner:
        cls = obj.get_class().get_name()
        if cls.startswith("NiagaraStatelessModule_") and obj.get_outer() == emitter:
            key = cls[len("NiagaraStatelessModule_"):]
            props = dict(modules.get(key, {}))
            props["bModuleEnabled"] = "True" if key in modules or key in always_on else "False"
            set_props(obj, props)
            tools.notify_changed(obj)
        elif cls == "NiagaraSpriteRendererProperties" and obj.get_outer() == emitter:
            set_props(obj, renderer_props)
            tools.notify_changed(obj)
    tools.notify_changed(emitter)
    tools.notify_changed(system)
    tools.compile_niagara_system(system)
    eal.save_loaded_asset(system)
    unreal.log_warning(f"FIRE_BUILD_OK {path}.{name}")


def build_fire(material, sheet):
    # The torch's X axis points away from the wall, Z up; the system sits at the flame's base.
    build_system("NS_TorchFire", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(50)}))",
        "FixedBounds": bounds((-90 * S, -90 * S, -40 * S), (90 * S, 90 * S, 200 * S)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(0.35, 0.6),
            "SpriteSizeDistribution": range2(42 * S, 58 * S),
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
            [(0.0, 0.55), (0.2, 0.8), (1.0, 0.2)],
            [(0.0, 0.75), (0.2, 1.2), (1.0, 0.6)])},
        # Yellow core, orange body, deep red tips that fade out. Many puffs overlap and add up,
        # so the colours stay moderate; much higher and the flame clips to a white blob.
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (3.0, 1.5, 0.4, 0.0)),
            (0.1, (2.8, 1.0, 0.18, 1.0)),
            (0.45, (2.2, 0.42, 0.05, 0.8)),
            (0.8, (0.9, 0.1, 0.015, 0.45)),
            (1.0, (0.35, 0.03, 0.005, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "None",
    }, sheet)


def build_smoke(material, sheet):
    # Starts above the flame tip (the actor places the component), drifts up and away from the wall.
    build_system("NS_TorchSmoke", {
        "SpawnInfos": f"((Type=Rate,Rate={constant(7)}))",
        "FixedBounds": bounds((-120 * S, -120 * S, -20 * S), (220 * S, 120 * S, 320 * S)),
    }, {
        "InitializeParticle": {
            "LifetimeDistribution": uniform_range(2.0, 3.2),
            "SpriteSizeDistribution": range2(24 * S, 34 * S),
            "SpriteRotationDistribution": uniform_range(0, 360),
            "ColorDistribution": ("(Values=((R=0.150000,G=0.125000,B=0.105000,A=1.000000),"
                                  "(R=0.150000,G=0.125000,B=0.105000,A=1.000000)),ValuesTimeRange=(X=0.000000,Y=1.000000),"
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
        "AccelerationForce": {"AccelerationDistribution": vector3(12 * S, 0, 6 * S)},
        "Drag": {"DragDistribution": constant(0.4)},
        "CurlNoiseForce": {"NoiseStrength": f(25 * S), "NoiseFrequency": "25.000000"},
        "SpriteRotationRate": {"RotationRateDistribution": uniform_range(-25, 25)},
        "ScaleSpriteSize": {"ScaleDistribution": size_curve([(0.0, 0.8), (1.0, 3.2)])},
        # Fades in, stays faint, fades out; alpha is the smoke's thickness.
        "ScaleColor": {"ScaleDistribution": color_curve([
            (0.0, (1, 1, 1, 0.0)),
            (0.2, (1, 1, 1, 0.45)),
            (0.6, (1, 1, 1, 0.3)),
            (1.0, (1, 1, 1, 0.0)),
        ])},
    }, {
        "Material": f"/Script/Engine.Material'{material.get_path_name()}'",
        "bCastShadows": "False",
        "SortMode": "ViewDepth",
    }, sheet)


make_writable()
build_glow()
fire_sheet = import_sheet(args.fire_sheet, "T_FirePuffs")
smoke_sheet = import_sheet(args.smoke_sheet, "T_SmokePuffs")
build_fire(build_fire_material(fire_sheet), fire_sheet)
build_smoke(build_smoke_material(smoke_sheet), smoke_sheet)

# Earlier versions drew the flame as flipbook cards; that material is no longer used.
if eal.does_asset_exist(f"{FX_DIR}/M_TorchFlame"):
    eal.delete_asset(f"{FX_DIR}/M_TorchFlame")
    unreal.log_warning("FIRE_BUILD_OK removed M_TorchFlame")
