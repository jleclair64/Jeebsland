# Imports the ferns (Tools/fern_build.py's T_Fern.png and SM_Fern*.fbx) into /Game/Ferns and builds their material /Game/M_Fern
# (build_materials.py's build_foliage: masked two-sided foliage, a Tint parameter the game sets, the grass's breeze on the frond tips,
# the palette's plant grade). No collision, no Nanite, a far LOD. Run by Tools/BuildFerns.ps1 with the editor closed (2026-12-07, agent lights).
import os
import unreal

lib = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
work = os.environ.get('JEEB_FERN_DIR', '').replace('\\', '/')
DST = '/Game/Ferns'
if not lib.does_directory_exist(DST): lib.make_directory(DST)

# the picture: colour with its cut-out in alpha; mips keep the fronds' coverage so far ferns don't thin to nothing
task = unreal.AssetImportTask()
task.filename = work + '/T_Fern.png'; task.destination_path = DST; task.destination_name = 'T_Fern'
task.replace_existing = True; task.automated = True; task.save = True
tools.import_asset_tasks([task])
tex = lib.load_asset(DST + '/T_Fern')
if tex is None: raise RuntimeError('FERNDIAG the picture did not import')
tex.set_editor_property('compression_no_alpha', False)
tex.set_editor_property('srgb', True)
tex.set_editor_property('max_texture_size', 1024)
for prop, val in (('do_scale_mips_for_alpha_coverage', True), ('alpha_coverage_thresholds', unreal.Vector4(0.0, 0.0, 0.0, 0.4))):
    try: tex.set_editor_property(prop, val)
    except Exception as e: unreal.log('FERNDIAG %s: %s' % (prop, e))
lib.save_asset(DST + '/T_Fern', only_if_is_dirty=False)

# the material: the defining part of build_materials.py, then build_foliage
_here = os.path.dirname(os.path.abspath(__file__))
_path = os.path.join(_here, 'build_materials.py')
with open(_path, 'r') as _f:
    _head = _f.read().split('# ---- everything above only defines')[0]
_g = {'__file__': _path, '__name__': 'build_materials_defs'}
exec(compile(_head, _path, 'exec'), _g)
#                     name      texture         tint                 lean cm  tips  lift
_g['build_foliage']('M_Fern', 'Ferns/T_Fern', (1.0, 1.0, 1.0, 0.0), 7.0, True, 0.25, param=True, gain=1.0, glow_amt=0.0, sss=0.35)   # (no glow: 0.03 of the colour showed as neon green at dusk, 2026-12-08)
mat = lib.load_asset('/Game/M_Fern')
if mat is None: raise RuntimeError('FERNDIAG M_Fern was not built')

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
    d.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    d.set_editor_property('build_nanite', False)
    return ui

for kind in ('FernA', 'FernB'):
    path = DST + '/SM_' + kind
    if lib.does_asset_exist(path): lib.delete_asset(path)
    task = unreal.AssetImportTask()
    task.filename = work + '/SM_' + kind + '.fbx'
    task.destination_path = DST; task.destination_name = 'SM_' + kind
    task.replace_existing = True; task.automated = True; task.save = True
    task.options = options()
    tools.import_asset_tasks([task])
    sm = lib.load_asset(path)
    if sm is None: raise RuntimeError('FERNDIAG %s did not import' % kind)
    lod = sub.import_lod(sm, 1, work + '/SM_' + kind + '_LOD1.fbx')
    for i in range(len(sm.static_materials)): sm.set_material(i, mat)
    sm.set_editor_property('light_map_resolution', 4)
    try:
        if hasattr(sub, 'set_lod_screen_sizes'): sub.set_lod_screen_sizes(sm, [1.0, 0.12])
    except Exception as e:
        unreal.log('FERNDIAG screen sizes: %s' % e)
    lib.save_asset(path, only_if_is_dirty=False)
    b = sm.get_bounding_box()
    unreal.log('FERNDIAG %s lods %d (lod1 %s) tris %s slots %d size %.0f x %.0f x %.0f cm' % (kind, sm.get_num_lods(), lod,
        [sm.get_num_triangles(l) for l in range(sm.get_num_lods())], len(sm.static_materials), b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z))
unreal.log('FERNDIAG done')
