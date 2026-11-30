# (2026-11-29, agent polish: "Video memory has been exhausted") The Fab packs shipped some colour and opacity textures with no mips and
# no streaming (always fully in video memory at full size): the grass atlas at 8192 (64 + 32 MB), the flower atlas (32 MB) and the
# spruce imposters and leaf opacity at 4096 (8 MB each). They get mips from their texture group (so they stream and draw sharper far
# off) and a size cap. Pivot-painter data textures (_PIV, _VEC) are left as they are: they must stay unfiltered single-mip data.
# Run: powershell Tools/PackTexturesCap.ps1 (editor closed)
import unreal
lib = unreal.EditorAssetLibrary
CAP = {
    "/Game/PN_GrassLibrary/Textures/grassTextures/MasterTextures/springGrass_Albedo_8k_I": 4096,
    "/Game/PN_GrassLibrary/Textures/grassTextures/MasterTextures/springGrass_Opacity_8k": 4096,
    "/Game/PN_MeadowFlowers/Textures/FlowerTextures/MasterTextures/Combined_Flowers_A": 4096,
    "/Game/PN_interactiveSpruceForest/Textures/MasterTextures/ModelTextures/Leaf_O": 2048,
}
for n in ("full_01_imposter_A_unlit", "full_01_imposter_O", "full_02_imposter_A_unlit", "full_02_imposter_O", "full_03_imposter_A_unlit", "full_03_imposter_O", "half_02_imposter_O"):
    CAP["/Game/PN_interactiveSpruceForest/Textures/Imposter/" + n] = 2048
for p, size in CAP.items():
    t = lib.load_asset(p)
    if t is None: unreal.log_warning("PACKCAP missing " + p); continue
    t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    t.set_editor_property("never_stream", False)
    t.set_editor_property("max_texture_size", size)
    lib.save_loaded_asset(t, False)
    unreal.log("PACKCAP %s -> %d with mips" % (p.split("/")[-1], size))
unreal.log("PACKCAP done")
