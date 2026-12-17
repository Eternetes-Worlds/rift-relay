"""Create the compositing material used to display the live hero in the HUD."""
import unreal as ue

path = "/Game/Effects/Champions"
name = "M_Stage"
editor = ue.EditorAssetLibrary
lib = ue.MaterialEditingLibrary
if editor.does_asset_exist(path + "/" + name):
    mat = ue.load_asset(path + "/" + name)
    lib.delete_all_material_expressions(mat)
else:
    tools = ue.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(name, path, ue.Material, ue.MaterialFactoryNew())
mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)
image = lib.create_material_expression(mat, ue.MaterialExpressionTextureObjectParameter, -900, 0)
image.set_editor_property("parameter_name", "Hero")
image.set_editor_property("texture", ue.load_asset("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"))
image.set_editor_property("sampler_type", ue.MaterialSamplerType.SAMPLERTYPE_COLOR)
coord = lib.create_material_expression(mat, ue.MaterialExpressionTextureCoordinate, -900, 220)
# Filter four subpixel samples, including coverage, before compositing. The
# capture stores scene-linear RGB and inverse opacity in the alpha channel.
op = lib.create_material_expression(mat, ue.MaterialExpressionCustom, -500, 0)
pins = []
for key in ["Frame", "UV"]:
    pin = ue.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)
op.set_editor_property("inputs", pins)
op.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT4)
op.set_editor_property("code", """
float2 stepUV = min(fwidth(UV.xy)*.27, float2(.0013,.0009));
float4 s = 0;
[unroll] for (int i=0; i<4; ++i) {
    float2 offset = stepUV*float2((i&1)?1:-1,(i&2)?1:-1);
    s += Texture2DSample(Frame,FrameSampler,UV.xy+offset)*.25;
}
float a = saturate(1.-s.a);
float3 c = max(s.rgb/max(a,.001),0.)*1.35;
return float4(pow(saturate(c*(2.08*c+.58)/(c*(2.03*c+.91)+.32)),.73),a);
""")
assert lib.connect_material_expressions(image, "", op, "Frame")
assert lib.connect_material_expressions(coord, "", op, "UV")
for opacity in [False, True]:
    mask = lib.create_material_expression(mat, ue.MaterialExpressionComponentMask, -250, 230 if opacity else 0)
    for channel in "rgba":
        mask.set_editor_property(channel, (channel == "a") == opacity)
    assert lib.connect_material_expressions(op, "", mask, "")
    prop = ue.MaterialProperty.MP_OPACITY if opacity else ue.MaterialProperty.MP_EMISSIVE_COLOR
    assert lib.connect_material_property(mask, "", prop)
assert editor.save_loaded_asset(mat, False)
ue.log("RR stage material saved")
