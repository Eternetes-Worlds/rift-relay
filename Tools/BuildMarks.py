"""Rebuild Rift Relay's procedural impact decal with Unreal's PythonScript commandlet."""
import unreal as ue

lib = ue.MaterialEditingLibrary
folder = "/Game/Effects"
name = "M_RelayImpact"
asset = folder + "/" + name
if ue.EditorAssetLibrary.does_asset_exist(asset):
    material = ue.load_asset(asset)
    lib.delete_all_material_expressions(material)
else:
    material = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())

material.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("material_domain", ue.MaterialDomain.MD_DEFERRED_DECAL)


def node(cls, x, y):
    return lib.create_material_expression(material, cls, x, y)


def connect(source, target, slot):
    assert lib.connect_material_expressions(source, "", target, slot)


color = node(ue.MaterialExpressionConstant3Vector, -320, -350)
color.set_editor_property("constant", ue.LinearColor(0.009, 0.006, 0.012, 1))
uv = node(ue.MaterialExpressionTextureCoordinate, -970, 0)
fade = node(ue.MaterialExpressionDecalLifetimeOpacity, -550, 240)
shape = node(ue.MaterialExpressionCustom, -680, 0)
arg = ue.CustomInput()
arg.set_editor_property("input_name", "MarkUV")
shape.set_editor_property("inputs", [arg])
shape.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT1)
shape.set_editor_property("description", "Charred center and broken radial rim")
shape.set_editor_property("code", """
float2 p = MarkUV * 2.0 - 1.0;
float r = length(p);
float a = atan2(p.y, p.x + 0.00001);
float rays = sin(11.0*a + sin(a*5.0))*0.55 + 0.45*cos(21.0*a + r*4.0);
float hash = frac(sin(dot(floor(p*34.0),float2(17.37,58.17)))*437.13);
float d = r * (1.0 + 0.19*rays) + 0.06*hash;
float pit = 1.0 - smoothstep(0.26,0.42,d);
float soot = (1.0 - smoothstep(0.32,0.87,d)) * (0.32+0.38*hash);
float streak = pow(saturate(rays),4.0) * (1.0-smoothstep(0.45,0.96,r));
return saturate(pit + soot + streak) * (1.0-smoothstep(0.86,0.99,r));
""")
connect(uv, shape, "MarkUV")
opacity = node(ue.MaterialExpressionMultiply, -280, 100)
connect(shape, opacity, "A")
connect(fade, opacity, "B")
assert lib.connect_material_property(color, "", ue.MaterialProperty.MP_BASE_COLOR)
assert lib.connect_material_property(opacity, "", ue.MaterialProperty.MP_OPACITY)
assert ue.EditorAssetLibrary.save_loaded_asset(material, False)
ue.log("Rift Relay impact material saved")
