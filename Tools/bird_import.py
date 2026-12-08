# Imports the ambient birds' two bodies (Tools/bird_build.py: SM_BirdFly.fbx, SM_BirdPerch.fbx) into /Game/Birds and builds their material
# /Game/Birds/M_Bird (2026-12-08, agent water; Source/Jeebsland/AmbientBirds.h). Run by Tools/BuildBirds.ps1 with the editor closed.
# M_Bird: lit, two-sided (thin wings), the paint from the vertex colour (Warm turns the slate-black toward a sparrow brown, for the small
# songbird flocks), a little gloss as a crow's feathers. The wing beat is World Position Offset: each wing point moves up and down by
# sin(Time x Rate + Phase) x Amp x (how far out along the wing it is, the vertex alpha)^1.5, in the mesh's own up (so it banks with the
# bird), with the wing tips swept a little back on the downstroke. Amp (cm in the mesh's own size: 0 glides, about 22 beats) and Rate
# (radians/s), Phase per bird, set by AAmbientBirds. Time moves the offset, so the motion vectors carry the beat (no smear under TSR).
import os
import unreal

lib = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
work = os.environ.get('JEEB_BIRD_DIR', '').replace('\\', '/')
DST = '/Game/Birds'
if not lib.does_directory_exist(DST): lib.make_directory(DST)


def log(s):
    unreal.log('BIRDDIAG ' + s)


# --- the material
MP = DST + '/M_Bird'
if lib.does_asset_exist(MP): lib.delete_asset(MP)
m = tools.create_asset('M_Bird', DST, unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property('two_sided', True)


def node(cls, **props):
    n = mel.create_material_expression(m, cls, 0, 0)
    for k, v in props.items(): n.set_editor_property(k, v)
    return n


def link(a, b, pin='', out=''):
    if not mel.connect_material_expressions(a, out, b, pin): log('could not connect %s -> %s.%s' % (a.get_name(), b.get_name(), pin))


def scalar(name, v): return node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=v)
def const(v): return node(unreal.MaterialExpressionConstant, r=v)
def mul(a, b):
    n = node(unreal.MaterialExpressionMultiply); link(a, n, 'A'); link(b, n, 'B'); return n
def add(a, b):
    n = node(unreal.MaterialExpressionAdd); link(a, n, 'A'); link(b, n, 'B'); return n


vc = node(unreal.MaterialExpressionVertexColor)
# paint: the vertex colour, warmed toward brown for the small songbirds
warm = scalar('Warm', 0.0)
brown = node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(3.4, 2.1, 1.15, 1.0))
lerp = node(unreal.MaterialExpressionLinearInterpolate); link(node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(1, 1, 1, 1)), lerp, 'A'); link(brown, lerp, 'B'); link(warm, lerp, 'Alpha')
rgb = node(unreal.MaterialExpressionComponentMask, r=True, g=True, b=True, a=False); link(vc, rgb)
mel.connect_material_property(mul(rgb, lerp), '', unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(const(0.42), '', unreal.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(const(0.5), '', unreal.MaterialProperty.MP_SPECULAR)
# the wing beat
t = node(unreal.MaterialExpressionTime)
ph = add(mul(t, scalar('Rate', 24.0)), scalar('Phase', 0.0))
sn = node(unreal.MaterialExpressionSine, period=6.2831853); link(ph, sn)
cs = node(unreal.MaterialExpressionCosine, period=6.2831853); link(ph, cs)
wa = node(unreal.MaterialExpressionMultiply, const_b=1.0); link(vc, wa, 'A', 'A')    # (alpha: the vertex colour's A pin)
w15 = node(unreal.MaterialExpressionPower, const_exponent=1.5); link(wa, w15, 'Base')
amp = scalar('Amp', 0.0)
up = mul(mul(sn, amp), w15)                       # cm up in the mesh's own frame
back = mul(mul(mul(cs, amp), w15), const(-0.25))  # the tips swept back on the downstroke
off = node(unreal.MaterialExpressionAppendVector); link(back, off, 'A')
yz = node(unreal.MaterialExpressionAppendVector); link(const(0.0), yz, 'A'); link(up, yz, 'B')
link(yz, off, 'B')
tw = node(unreal.MaterialExpressionTransform)
tw.set_editor_property('transform_source_type', unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
tw.set_editor_property('transform_type', unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
link(off, tw)
mel.connect_material_property(tw, '', unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
mel.recompile_material(m)
lib.save_asset(MP, only_if_is_dirty=False)
log('M_Bird built')

# --- the meshes
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')


def options():
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_animations', False)
    d = ui.get_editor_property('static_mesh_import_data')
    d.set_editor_property('combine_meshes', True)
    d.set_editor_property('auto_generate_collision', False)
    d.set_editor_property('generate_lightmap_u_vs', False)
    d.set_editor_property('convert_scene', True)
    d.set_editor_property('vertex_color_import_option', unreal.VertexColorImportOption.REPLACE)
    d.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS)
    d.set_editor_property('build_nanite', False)
    return ui


for name in ('SM_BirdFly', 'SM_BirdPerch'):
    path = DST + '/' + name
    if lib.does_asset_exist(path): lib.delete_asset(path)
    task = unreal.AssetImportTask()
    task.filename = work + '/' + name + '.fbx'
    task.destination_path = DST; task.destination_name = name
    task.replace_existing = True; task.automated = True; task.save = True
    task.options = options()
    tools.import_asset_tasks([task])
    sm = lib.load_asset(path)
    if sm is None: raise RuntimeError('BIRDDIAG %s did not import' % name)
    for i in range(len(sm.static_materials)): sm.set_material(i, m)
    sm.set_editor_property('light_map_resolution', 4)
    lib.save_asset(path, only_if_is_dirty=False)
    b = sm.get_bounding_box()
    log('%s tris %d slots %d x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f cm' % (name, sm.get_num_triangles(0), len(sm.static_materials), b.min.x, b.max.x, b.min.y, b.max.y, b.min.z, b.max.z))
log('done')
