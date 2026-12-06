# Contact sheet of one room's pictures (test only): blender -b -P Tools/room_sheet.py -- <Saved/Shots dir> <ShotName> <out.png> [cols]
# (Blender's own Python has no PIL; numpy and bpy do the tiling; each picture is shrunk to 1/2.)
import sys, os, glob, bpy, numpy as np
d, name, out = sys.argv[sys.argv.index("--") + 1:][:3]
cols = int(sys.argv[-1]) if sys.argv[-1].isdigit() else 3
files = sorted(glob.glob(os.path.join(d, name + "_*.png")), key=lambda p: int(p.rsplit("_", 1)[1][:-4]))
tiles = []
for f in files:
    im = bpy.data.images.load(f)
    w, h = im.size
    a = np.array(im.pixels[:], dtype=np.float32).reshape(h, w, 4)[::2, ::2]
    tiles.append(a)
th, tw = tiles[0].shape[:2]
rows = (len(tiles) + cols - 1) // cols
sheet = np.zeros((rows * th, cols * tw, 4), np.float32); sheet[..., 3] = 1
for i, t in enumerate(tiles):
    r, c = divmod(i, cols)
    sheet[(rows - 1 - r) * th:(rows - r) * th, c * tw:(c + 1) * tw] = t
img = bpy.data.images.new("sheet", cols * tw, rows * th)
img.pixels = sheet.ravel().tolist()
img.filepath_raw = out; img.file_format = "PNG"; img.save()
print("SHEET", out, len(tiles))
