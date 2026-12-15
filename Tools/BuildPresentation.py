"""Build the menu sound and the shared procedural metal finish with Unreal Python."""
from pathlib import Path
import unreal as ue

folder = "/Game/Effects"
editor = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
task = ue.AssetImportTask()
for key, value in {
    'filename': str(Path(ue.Paths.project_saved_dir()).resolve() / "Afterglow.wav"),
    'destination_path': folder,
    'automated': True, 'replace_existing': True, 'save': True
}.items():
    task.set_editor_property(key, value)
tools.import_asset_tasks([task])
music = ue.load_asset(folder + "/Afterglow")
assert music
music.set_editor_property("looping", True)
assert editor.save_loaded_asset(music, False)
ue.log("RR menu loop imported")

lib = ue.MaterialEditingLibrary
name = "M_RelayAlloy"
asset = folder + "/" + name
if editor.does_asset_exist(asset):
    material = ue.load_asset(asset)
    lib.delete_all_material_expressions(material)
else:
    material = tools.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
material.set_editor_property("used_with_instanced_static_meshes", True)


def node(cls, x, y):
    return lib.create_material_expression(material, cls, x, y)


def output(expr, prop):
    assert lib.connect_material_property(expr, "", prop)


uv = node(ue.MaterialExpressionTextureCoordinate, -1050, 90)
colour = node(ue.MaterialExpressionVectorParameter, -1040, -320)
colour.set_editor_property("parameter_name", "Finish")
colour.set_editor_property("default_value", ue.LinearColor(.12, .18, .25, 1))


def custom(y, label, code, kind=ue.CustomMaterialOutputType.CMOT_FLOAT3, paint=False):
    expr = node(ue.MaterialExpressionCustom, -560, y)
    args = []
    for key in (["Coord", "Paint"] if paint else ["Coord"]):
        arg = ue.CustomInput()
        arg.set_editor_property("input_name", key)
        args.append(arg)
    expr.set_editor_property("inputs", args)
    expr.set_editor_property("output_type", kind)
    expr.set_editor_property("description", label)
    expr.set_editor_property("code", code)
    assert lib.connect_material_expressions(uv, "", expr, "Coord")
    if paint:
        assert lib.connect_material_expressions(colour, "", expr, "Paint")
    return expr


# Screen-space filtering keeps machining marks from sparkling on distant pickups.
base = custom(-300, "Satin enamel, machining grain and exposed edges", """
float2 p = frac(Coord);
float2 edge = min(p,1.0-p);
float d = min(edge.x,edge.y);
float2 px = fwidth(Coord);
float fine = 1.0-smoothstep(0.002,0.016,max(px.x,px.y));
float2 cell = floor(p*float2(34.,310.));
float3 q = frac(cell.xyx*float3(.1031,.1030,.0973));
q += dot(q,q.yzx+33.33);
float grain = frac((q.x+q.y)*q.z);
float brush = sin(1440.*p.y+3.*sin(41.*p.x));
float sheen = .94+.09*cos(5.6*p.y)+fine*(.15*(grain-.5)+.035*brush);
float scratch = smoothstep(.971,1.,grain)*fine;
float rim = (1.-smoothstep(.003,.032,d))*(1.-smoothstep(.015,.12,max(px.x,px.y)));
float wear = rim*(.18+fine*.34*grain)+scratch*.26;
return lerp(Paint.rgb*sheen,float3(.64,.72,.79),wear);
""", paint=True)
output(base, ue.MaterialProperty.MP_BASE_COLOR)
normal = custom(190, "Rolled panel edges", """
float2 p=frac(Coord);
float2 slope=smoothstep(0.,.055,p)-smoothstep(0.,.055,1.-p);
float2 mask=1.-smoothstep(.02,.13,fwidth(Coord));
return normalize(float3(.56*slope*mask,1.));
""")
output(normal, ue.MaterialProperty.MP_NORMAL)
rough = custom(440, "Brushed roughness", """
float2 p=frac(Coord);
float2 edge=min(p,1.-p);
return .27+.18*smoothstep(.0,.08,min(edge.x,edge.y))+
    .07*sin(p.y*680.)*(1.-smoothstep(.003,.015,fwidth(Coord.y)));
""", ue.CustomMaterialOutputType.CMOT_FLOAT1)
output(rough, ue.MaterialProperty.MP_ROUGHNESS)
metal = node(ue.MaterialExpressionConstant,-380,-55)
metal.set_editor_property("r", .32)
output(metal, ue.MaterialProperty.MP_METALLIC)
assert editor.save_loaded_asset(material, False)
ue.log("RR alloy saved")

# Bevel the shared panel mesh offline. No Geometry Script plugin at runtime.
panel_path = folder + "/SM_RelayPanel"
if not editor.does_asset_exist(panel_path):
    mesh = ue.DynamicMesh()
    ue.GeometryScript_Primitives.append_box(
        mesh, ue.GeometryScriptPrimitiveOptions(), ue.Transform(),
        origin=ue.GeometryScriptPrimitiveOriginMode.CENTER)
    bevel = ue.GeometryScriptMeshBevelOptions()
    bevel.set_editor_property("bevel_distance", 7.0)
    ue.GeometryScript_MeshModeling.apply_mesh_polygroup_bevel(mesh, bevel)
    ue.GeometryScript_Normals.set_per_face_normals(mesh)
    settings = ue.GeometryScriptCreateNewStaticMeshAssetOptions()
    settings.set_editor_property("enable_recompute_tangents", True)
    panel, outcome = ue.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(
        mesh, panel_path, settings)
    assert panel and editor.save_loaded_asset(panel, False)
    ue.log("RR panel saved: " + str(mesh.get_triangle_count()))
