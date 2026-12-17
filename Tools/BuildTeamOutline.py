"""Rebuild the team silhouette material via the Unreal PythonScript commandlet."""
import unreal as ue

path = '/Game/Effects'
name = 'M_TeamOutline'
lib = ue.MaterialEditingLibrary
editor = ue.EditorAssetLibrary
if editor.does_asset_exist(path+'/'+name):
    mat = ue.load_asset(path+'/'+name)
    lib.delete_all_material_expressions(mat)
else:
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, path, ue.Material, ue.MaterialFactoryNew())
mat.set_editor_property('material_domain', ue.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property('blendable_location', ue.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)

# Explicit scene inputs declare all texture dependencies to the material compiler.
sources = dict(Scene=ue.SceneTextureId.PPI_POST_PROCESS_INPUT0,
               Depth=ue.SceneTextureId.PPI_SCENE_DEPTH,
               SuitDepth=ue.SceneTextureId.PPI_CUSTOM_DEPTH,
               TeamId=ue.SceneTextureId.PPI_CUSTOM_STENCIL)
edge = lib.create_material_expression(mat, ue.MaterialExpressionCustom, -440, 0)
args = []
for key in sources:
    pin = ue.CustomInput()
    pin.set_editor_property('input_name', key)
    args.append(pin)
edge.set_editor_property('inputs', args)
edge.set_editor_property('output_type', ue.CustomMaterialOutputType.CMOT_FLOAT3)
edge.set_editor_property('description', 'Visible team outlines')
edge.set_editor_property('code', """
// Leave the interior untouched. Stencil 1 and 2 correspond to Relay::Side(0/1).
if (TeamId.r > 0 && SuitDepth.r <= Depth.r + 0.5) return Scene.rgb;
float2 uv = GetDefaultSceneTextureUV(Parameters, PPI_CustomStencil);
float2 texel = GetSceneTextureBufferSize(PPI_CustomStencil).zw;
float radius = clamp(round(GetSceneTextureViewSize(PPI_CustomStencil).y / 440.0), 2.0, 6.0);
const float2 ring[8] = {
    float2(1,0), float2(-1,0), float2(0,1), float2(0,-1),
    float2(.707,.707), float2(-.707,.707), float2(.707,-.707), float2(-.707,-.707)
};
float team = 0;
float nearest = Depth.r + 0.5;
float coverage = 0;
[unroll] for (int i = 0; i < 8; ++i)
{
    float2 q = ClampSceneTextureUV(uv + round(radius * ring[i]) * texel, PPI_CustomStencil);
    float id = SceneTextureLookup(q, PPI_CustomStencil, false).r;
    [branch] if (id == 1 || id == 2)
    {
        float z = SceneTextureLookup(q, PPI_CustomDepth, false).r;
        // Check the tap AND the output pixel so a wall cannot reveal a hidden suit.
        if (z <= Depth.r + 0.5 && z <= SceneTextureLookup(q, PPI_SceneDepth, false).r + 0.5)
        {
            coverage += 1;
            if (z <= nearest)
            {
                nearest = z;
                team = id;
            }
        }
    }
}
if (team == 0) return Scene.rgb;
float3 color = (team == 1 ? float3(65,235,255) : float3(255,105,75)) / 255.0;
// Soften the outermost single-tap pixels without washing out narrow silhouettes.
return lerp(Scene.rgb, color, saturate(.28 + .32 * coverage));
""")
for index, (key, source) in enumerate(sources.items()):
    node = lib.create_material_expression(mat, ue.MaterialExpressionSceneTexture, -860, 225*index)
    node.set_editor_property('scene_texture_id', source)
    assert lib.connect_material_expressions(node, '', edge, key)
assert lib.connect_material_property(edge, '', ue.MaterialProperty.MP_EMISSIVE_COLOR)
assert editor.save_loaded_asset(mat, False)
