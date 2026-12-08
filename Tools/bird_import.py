# Imports the ambient birds' four bodies (Tools/bird_meshy.py: Art/Birds/SM_CrowFly, SM_CrowPerch, SM_SongFly, SM_SongPerch .fbx, each with
# its painted T_<name>.png) into /Game/Birds and builds their material /Game/Birds/M_BirdTex and one instance MI_<name> each (2026-12-08,
# agent water, round 2; Source/Jeebsland/AmbientBirds.h). Run by Tools/BuildBirds.ps1 with the editor closed.
# M_BirdTex: lit, two-sided (thin wing feathers), the paint from the Tex parameter (the model's own picture), a little gloss. The wing beat is World Position Offset: each wing point moves up and down by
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
MP = DST + '/M_BirdTex'
for old in ('/M_Bird', '/SM_BirdFly', '/SM_BirdPerch'):   # (round 1's Blender birds)
    if lib.does_asset_exist(DST + old): lib.delete_asset(DST + old)
if lib.does_asset_exist(MP): lib.delete_asset(MP)
m = tools.create_asset('M_BirdTex', DST, unreal.Material, unreal.MaterialFactoryNew())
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
tex = node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name='Tex')
tex.set_editor_property('texture', unreal.load_asset('/Engine/EngineResources/DefaultTexture'))
rgb = node(unreal.MaterialExpressionComponentMask, r=True, g=True, b=True, a=False); link(tex, rgb)
mel.connect_material_property(rgb, '', unreal.MaterialProperty.MP_BASE_COLOR)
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
log('M_BirdTex built')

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


def import_texture(name):
    path = DST + '/T_' + name
    if lib.does_asset_exist(path): lib.delete_asset(path)
    task = unreal.AssetImportTask()
    task.filename = work + '/T_' + name + '.png'
    task.destination_path = DST; task.destination_name = 'T_' + name
    task.replace_existing = True; task.automated = True; task.save = True
    tools.import_asset_tasks([task])
    t = lib.load_asset(path)
    if t is None: raise RuntimeError('BIRDDIAG T_%s did not import' % name)
    t.set_editor_property('max_texture_size', 1024)
    lib.save_asset(path, only_if_is_dirty=False)
    return t


for name in ('CrowFly', 'CrowPerch', 'SongFly', 'SongPerch'):
    t = import_texture(name)
    mip = DST + '/MI_' + name
    if lib.does_asset_exist(mip): lib.delete_asset(mip)
    mi = tools.create_asset('MI_' + name, DST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, m)
    mel.set_material_instance_texture_parameter_value(mi, 'Tex', t)
    lib.save_asset(mip, only_if_is_dirty=False)
    path = DST + '/SM_' + name
    if lib.does_asset_exist(path): lib.delete_asset(path)
    task = unreal.AssetImportTask()
    task.filename = work + '/SM_' + name + '.fbx'
    task.destination_path = DST; task.destination_name = 'SM_' + name
    task.replace_existing = True; task.automated = True; task.save = True
    task.options = options()
    tools.import_asset_tasks([task])
    sm = lib.load_asset(path)
    if sm is None: raise RuntimeError('BIRDDIAG %s did not import' % name)
    for i in range(len(sm.static_materials)): sm.set_material(i, mi)
    sm.set_editor_property('light_map_resolution', 4)
    lib.save_asset(path, only_if_is_dirty=False)
    b = sm.get_bounding_box()
    log('SM_%s tris %d slots %d x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f cm' % (name, sm.get_num_triangles(0), len(sm.static_materials), b.min.x, b.max.x, b.min.y, b.max.y, b.min.z, b.max.z))
log('done')
