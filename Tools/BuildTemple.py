"""Bake reusable temple materials and four-sided stone profiles. Unreal Python."""
import unreal as ue

folder = "/Game/Effects"
editor = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
lib = ue.MaterialEditingLibrary


def material(name):
    if editor.does_asset_exist(folder+"/"+name):
        m = ue.load_asset(folder+"/"+name)
        lib.delete_all_material_expressions(m)
    else:
        m = tools.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    m.set_editor_property("used_with_instanced_static_meshes", True)
    return m


def node(cls, x, y):
    return lib.create_material_expression(mat, cls, x, y)


def shader(label, code, target, **inputs):
    op = node(ue.MaterialExpressionCustom, -500, 0)
    args = []
    for key in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        args.append(pin)
    op.set_editor_property("inputs", args)
    op.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
    op.set_editor_property("description", label)
    op.set_editor_property("code", code)
    for key, source in inputs.items():
        assert lib.connect_material_expressions(source, "", op, key)
    assert lib.connect_material_property(op, "", target)


mat = material("M_SetStone")
tint = node(ue.MaterialExpressionVectorParameter, -900, -80)
tint.set_editor_property("parameter_name", "Stone")
tint.set_editor_property("default_value", ue.LinearColor(.67, .42, .24, 1))
shader("Sedimentary bands, quartz and wind erosion", """
struct Mineral {
    float4 hash(float4 n) {
        n=frac(n*.1031);
        n*=n+33.33;
        return frac(n*(n+n));
    }
    float noise(float3 p) {
        float3 v=floor(p), t=frac(p);
        t=t*t*(3.-2.*t);
        float4 n=dot(v,float3(1.,157.,113.))+float4(0.,1.,157.,158.);
        float4 a=lerp(hash(n),hash(n+113.),t.z);
        return lerp(lerp(a.x,a.y,t.x),lerp(a.z,a.w,t.x),t.y);
    }
};
Mineral m;
float3 p=At.xyz+float3(6321.,2317.,875.);
float width=length(fwidth(p));
float a=m.noise(p*.0041);
float b=m.noise(p*.028+a*2.);
float c=m.noise(p*.14+b*.8);
float layer=p.z*.31+p.x*.027+p.y*.021+10.*a+2.6*b+.4*c;
float veins=sin(layer)*.047+sin(layer*2.7)*.023;
float grain=m.noise(p*1.25);
float fine=1.-smoothstep(.6,4.,width);
float pits=smoothstep(.72,.93,grain)*fine;
float light=1.+.27*(a-.5)+.22*(b-.5)+.2*(c-.5)+
    veins*(1.-smoothstep(3.,16.,width))+fine*.28*(grain-.5)-.31*pits;
return Stone.rgb*light*lerp(float3(1.05,.94,.85),float3(.97,1.,1.05),b);
""", ue.MaterialProperty.MP_BASE_COLOR, Stone=tint, At=node(ue.MaterialExpressionWorldPosition, -900, 110))
rough = node(ue.MaterialExpressionConstant, -340, 210)
rough.set_editor_property("r", .78)
assert lib.connect_material_property(rough, "", ue.MaterialProperty.MP_ROUGHNESS)
assert editor.save_loaded_asset(mat, False)
ue.log("RR sandstone saved")

mat = material("M_SetSky")
mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)
shader("Desert haze and sun", """
float3 d=-normalize(Eye.xyz);
float h=saturate(d.z);
float3 sky=lerp(float3(1.52,.98,.53),float3(.12,.52,.79),smoothstep(.0,.44,h));
sky=lerp(sky,float3(.028,.16,.52),smoothstep(.36,1.,h));
float dist=length(d-normalize(float3(-.84,-.54,.56)));
return sky+float3(1.,.69,.32)*(.67*exp(-6.*dist)+4.*(1.-smoothstep(.045,.048,dist)));
""", ue.MaterialProperty.MP_EMISSIVE_COLOR, Eye=node(ue.MaterialExpressionCameraVectorWS, -900, 0))
assert editor.save_loaded_asset(mat, False)
ue.log("RR sky saved")

for name, ratio in (("SM_SetCap", .002), ("SM_SetPylon", .78)):
    path = folder + "/" + name
    if editor.does_asset_exist(path):
        continue
    mesh = ue.DynamicMesh()
    xf = ue.Transform(rotation=ue.Rotator(yaw=45))
    ue.GeometryScript_Primitives.append_cone(
        mesh, ue.GeometryScriptPrimitiveOptions(), xf, 70.710678, 70.710678*ratio,
        100, 4, 1, True, ue.GeometryScriptPrimitiveOriginMode.CENTER)
    ue.GeometryScript_Normals.set_per_face_normals(mesh)
    opts = ue.GeometryScriptCreateNewStaticMeshAssetOptions()
    panel, outcome = ue.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, path, opts)
    assert panel and editor.save_loaded_asset(panel, False)
    ue.log("RR " + name + " " + str(mesh.get_triangle_count()))
