"""Shared helpers for the headless FX build scripts (ue_build_fire.py, ue_build_lightning.py).

Particle materials are built from expression nodes, and Niagara lightweight (stateless) emitters are
copied from Niagara's FountainLightweight template. The emitters keep their settings in protected
properties that Python cannot reach, so they are written as text through UGrimVaultEditorTools (the
format the details panel uses for Copy and Paste). `marker` is the line prefix a script greps for.
"""
import os
import stat

import unreal

TEMPLATE = "/Niagara/DefaultAssets/Templates/Systems/FountainLightweight"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.GrimVaultEditorTools
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())


def make_writable(game_dir):
    """.uasset files are LFS "lockable", so git checks them out read-only until locked; with no lock
    server that flag only blocks saving, so clear it on the assets in game_dir (/Game/...)."""
    content = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
    folder = os.path.join(content, *game_dir[len("/Game/"):].split("/"))
    for name in os.listdir(folder) if os.path.isdir(folder) else []:
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            os.chmod(path, os.stat(path).st_mode | stat.S_IWRITE)


# --- Materials -------------------------------------------------------------------------------------

def new_material(fx_dir, name, blend):
    path = f"{fx_dir}/{name}"
    if eal.does_asset_exist(path):
        mat = eal.load_asset(path)
        lib.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset(name, fx_dir, unreal.Material, unreal.MaterialFactoryNew())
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


def save_material(mat, fx_dir, name, marker):
    lib.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log_warning(f"{marker} {fx_dir}/{name}.{name}")


def import_sheet(path, fx_dir, name, marker, fallback):
    """Imports the sheet (relative to the project folder) as fx_dir/name, or returns None when the
    file does not exist; `fallback` says what is used instead."""
    full = os.path.join(PROJECT, path)
    if not os.path.isfile(full):
        unreal.log_warning(f"{marker} no sheet at {path}; using {fallback}")
        return None
    task = unreal.AssetImportTask()
    task.filename = full
    task.destination_path = fx_dir
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    asset_tools.import_asset_tasks([task])
    tex = eal.load_asset(f"{fx_dir}/{name}")
    if tex is None:
        raise RuntimeError(f"import failed: {full}")
    # Brightness is density, not colour; the particle colours it.
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
    # FX spawn at runtime, so streamed mips would start blurry.
    tex.set_editor_property("never_stream", True)
    eal.save_loaded_asset(tex)
    unreal.log_warning(f"{marker} {fx_dir}/{name}.{name}")
    return tex


def sheet_cell(mat, sheet, blend=True):
    """The sheet cell the particle shows, as a node and its output. With blend it fades into the next cell
    (two texture reads); without, one read."""
    node = lib.create_material_expression(mat, unreal.MaterialExpressionParticleSubUV, -700, 0)
    node.set_editor_property("texture", sheet)
    node.set_editor_property("blend", blend)
    # Plain Grayscale fails to compile and the sprites turn into grey checker squares.
    node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    return node, "R"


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


def sheet_settings(sheet, frames, blend, modules, renderer_props):
    """With a sheet: the renderer cuts it into cells and SubUVAnimation gives each particle a random one."""
    if sheet is None:
        return
    renderer_props["SubImageSize"] = f"(X={f(frames)},Y={f(frames)})"
    renderer_props["bSubImageBlend"] = "True" if blend else "False"
    modules.setdefault("SubUVAnimation", {
        "NumFrames": str(frames * frames),
        "AnimationMode": "Random",
        "RandomChangeInterval": "10.000000",
    })


def build_system(fx_dir, name, emitter_props, modules, renderer_props, sheet, frames, marker, blend=True):
    """Sets the one lightweight emitter of fx_dir/name, copying the template first if it is missing.

    modules maps a module class suffix (InitializeParticle, AddVelocity, ...) to its properties.
    Modules not listed are switched off, so only what is set here runs. An existing system is updated
    in place (a delete and copy under the same name fails within one run), so a property dropped from
    the script keeps its last value until the asset is deleted."""
    sheet_settings(sheet, frames, blend, modules, renderer_props)
    path = f"{fx_dir}/{name}"
    if eal.does_asset_exist(path):
        system = eal.load_asset(path)
    else:
        # Engine plugin content is not in the commandlet's asset registry, so copy the loaded object.
        system = asset_tools.duplicate_asset(name, fx_dir, unreal.load_asset(TEMPLATE))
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
    unreal.log_warning(f"{marker} {path}.{name}")
    return system
