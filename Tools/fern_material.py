# Rebuilds only /Game/M_Fern (no Blender, no meshes), 2026-12-08: run with the editor closed,
#   UnrealEditor-Cmd.exe <project> -run=pythonscript -script=Tools/fern_material.py  (take a uqueue build slot first)
import os
import unreal
lib = unreal.EditorAssetLibrary
_here = os.path.dirname(os.path.abspath(__file__))
_path = os.path.join(_here, 'build_materials.py')
with open(_path, 'r') as _f:
    _head = _f.read().split('# ---- everything above only defines')[0]
_g = {'__file__': _path, '__name__': 'build_materials_defs'}
exec(compile(_head, _path, 'exec'), _g)
_g['build_foliage']('M_Fern', 'Ferns/T_Fern', (1.0, 1.0, 1.0, 0.0), 7.0, True, 0.25, param=True, gain=1.0, glow_amt=0.0, sss=0.35)
unreal.log('FERNDIAG material done')
