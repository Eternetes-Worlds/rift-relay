"""UE PythonScript commandlet. Imports the exported Blender kit without collision."""
from pathlib import Path
import unreal as ue

dest='/Game/Effects/Fort'
src=Path(ue.Paths.project_saved_dir()).resolve()/'Fort'
tools=ue.AssetToolsHelpers.get_asset_tools()
editor=ue.EditorAssetLibrary
lib=ue.MaterialEditingLibrary
if not editor.does_directory_exist(dest):
    editor.make_directory(dest)


def material(name):
    if editor.does_asset_exist(dest+'/'+name):
        m=ue.load_asset(dest+'/'+name)
        lib.delete_all_material_expressions(m)
    else:
        m=tools.create_asset(name,dest,ue.Material,ue.MaterialFactoryNew())
    m.set_editor_property('used_with_instanced_static_meshes',True)
    return m


mat=material('M_Fort')
uvs={}
for index,label in enumerate(['UV','RG','Finish']):
    uv=lib.create_material_expression(mat,ue.MaterialExpressionTextureCoordinate,-1000,260*index)
    uv.set_editor_property('coordinate_index',index)
    uvs[label]=uv



for i,name in enumerate(['Rubble','Flagstone','Rubble_N','Flagstone_N']):
    label='T_'+name
    task=ue.AssetImportTask()
    for key,val in dict(filename=str(src/(label+'.png')),destination_path=dest,
                        automated=True,replace_existing=True,save=False).items():
        task.set_editor_property(key,val)
    tools.import_asset_tasks([task])
    tex=ue.load_asset(dest+'/'+label)
    assert tex and task.get_objects(),label
    if i>=2:
        tex.set_editor_property('compression_settings',ue.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property('srgb',False)
        tex.set_editor_property('flip_green_channel',True)
    assert editor.save_loaded_asset(tex,False)
    sample=lib.create_material_expression(mat,ue.MaterialExpressionTextureSample,-1120,830+300*i)
    sample.set_editor_property('texture',tex)
    if i>=2:
        sample.set_editor_property('sampler_type',ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    uvs[name]=sample
    ue.log('FORT '+label)

def output(target,y,expr,scalar=False):
    op=lib.create_material_expression(mat,ue.MaterialExpressionCustom,-440,y)
    args=[]
    pins={key:v for key,v in uvs.items() if key in ['RG','Finish'] or key in expr}
    for key in pins:
        pin=ue.CustomInput()
        pin.set_editor_property('input_name',key)
        args.append(pin)
    op.set_editor_property('inputs',args)
    kind=ue.CustomMaterialOutputType
    op.set_editor_property('output_type',kind.CMOT_FLOAT1 if scalar else kind.CMOT_FLOAT3)
    op.set_editor_property('description','Fort '+str(target).split('.')[1].split(':')[0])
    op.set_editor_property('code','float k=round(Finish.y*8); float3 c=float3(RG.xy,Finish.x); '+expr)
    for pin,value in pins.items():
        assert lib.connect_material_expressions(value,'',op,pin)
    assert lib.connect_material_property(op,'',target)



p=ue.MaterialProperty
output(p.MP_BASE_COLOR,-235,"""
float3 rock=Rubble.rgb, flags=Flagstone.rgb;
float veins=dot(flags,float3(.333,.333,.333));
float weather=.76+veins*1.14;
if(k==0) return c*rock;
if(k==1) return c*flags;
if(k==6) {
    float2 tile=UV*float2(12.,9.);
    tile.x+=.5*fmod(floor(tile.y),2.);
    float2 q=frac(tile);
    float joint=min(min(q.x,1.-q.x),min(q.y,1.-q.y));
    return c*weather*lerp(.54,1.,smoothstep(.0,.075,joint));
}
return c*weather;
""")
output(p.MP_NORMAL,40,"""
float3 n=k==0 ? Rubble_N.rgb : Flagstone_N.rgb;
return normalize(float3(n.xy*(k<2?.83:.16),n.z));
""")
output(p.MP_ROUGHNESS,274,'return k==3 ? .32 : k==1 ? .57+.5*Flagstone.r : .78;',True)
output(p.MP_METALLIC,458,'return k==3 ? .63 : .016;',True)
output(p.MP_EMISSIVE_COLOR,640,'return k==4 ? c*2.85 : (k==5 ? c*.13 : float3(0,0,0));')
assert editor.save_loaded_asset(mat,False)

stone=mat
mat=material('M_FortCourt')
p=ue.MaterialProperty
for suffix,port in [('',p.MP_BASE_COLOR),('_N',p.MP_NORMAL)]:
    label='T_Court'+suffix
    task=ue.AssetImportTask()
    for key,val in dict(filename=str(src/(label+'.png')),destination_path=dest,
                        automated=True,replace_existing=True,save=False).items():
        task.set_editor_property(key,val)
    tools.import_asset_tasks([task])
    tex=ue.load_asset(dest+'/'+label)
    assert tex and task.get_objects(),label
    if suffix:
        tex.set_editor_property('compression_settings',ue.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property('srgb',False)
        tex.set_editor_property('flip_green_channel',True)
    assert editor.save_loaded_asset(tex,False)
    sample=lib.create_material_expression(mat,ue.MaterialExpressionTextureSample,-525,380 if suffix else 0)
    sample.set_editor_property('texture',tex)
    if suffix:
        sample.set_editor_property('sampler_type',ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    assert lib.connect_material_property(sample,'',port)
rough=lib.create_material_expression(mat,ue.MaterialExpressionConstant,-320,233)
rough.set_editor_property('r',.57)
assert lib.connect_material_property(rough,'',p.MP_ROUGHNESS)
assert editor.save_loaded_asset(mat,False)
court=mat

mat=material('M_FortSpring')
uv=lib.create_material_expression(mat,ue.MaterialExpressionTextureCoordinate,-1000,0)
clock=lib.create_material_expression(mat,ue.MaterialExpressionTime,-1000,228)
water=lib.create_material_expression(mat,ue.MaterialExpressionCustom,-591,0)
args=[]
for key in ('Coord','ClockSec'):
    pin=ue.CustomInput()
    pin.set_editor_property('input_name',key)
    args.append(pin)
water.set_editor_property('inputs',args)
water.set_editor_property('output_type',ue.CustomMaterialOutputType.CMOT_FLOAT3)
water.set_editor_property('code',"""
float t = ClockSec;
float2 a = Coord*56.;
float phase = sin(a.y*1.77 + a.x*.31 - t*3.9) + .76*sin(a.x+t*2.7 + cos(a.y));
float rings = sin(95.*length(Coord.xy)-t*4.8+.65*phase);
float foam = smoothstep(1.43,2.1,phase+rings*.68);
return lerp(float3(.028,.231,.272),float3(.74,1.26,1.4),.081*(rings+1.)+foam*.84);
""")
assert lib.connect_material_expressions(uv,'',water,'Coord')
assert lib.connect_material_expressions(clock,'',water,'ClockSec')
for port in [p.MP_BASE_COLOR,p.MP_EMISSIVE_COLOR]:
    assert lib.connect_material_property(water,'',port)
rough=lib.create_material_expression(mat,ue.MaterialExpressionConstant,-320,220)
rough.set_editor_property('r',.18)
assert lib.connect_material_property(rough,'',p.MP_ROUGHNESS)
assert editor.save_loaded_asset(mat,False)
spring=mat

labels='Deck Curtain Pier Cover Rail Stair Arch Minster Spire Window West East Beacon Fir Crag Seal Court Portal Sanctum Chalice Crown Canopy Sentinel Fountain Flow Pine Range'
for label in labels.split():
    name='SM_Fort'+label
    fbx=src/(name+'.fbx')
    assert fbx.exists(),name
    opt=ue.FbxImportUI()
    for key,val in dict(automated_import_should_detect_type=False,import_mesh=True,import_as_skeletal=False,
                        mesh_type_to_import=ue.FBXImportType.FBXIT_STATIC_MESH,import_animations=False,
                        import_textures=False,import_materials=False).items():
        opt.set_editor_property(key,val)
    sub=opt.get_editor_property('static_mesh_import_data')
    for key,val in dict(combine_meshes=True,auto_generate_collision=False,generate_lightmap_u_vs=False,
                        convert_scene=True,convert_scene_unit=True,
                        normal_import_method=ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        sub.set_editor_property(key,val)
    task=ue.AssetImportTask()
    for key,val in dict(filename=str(fbx),destination_path=dest,destination_name=name,automated=True,
                        replace_existing=True,save=False,options=opt,factory=ue.FbxFactory()).items():
        task.set_editor_property(key,val)
    tools.import_asset_tasks([task])
    mesh=ue.load_asset(dest+'/'+name)
    assert mesh and task.get_objects(),name
    assert len(mesh.get_editor_property('static_materials'))==1
    mesh.set_material(0,{'Court':court,'Flow':spring}.get(label,stone))
    assert editor.save_loaded_asset(mesh,False)
    box=mesh.get_bounding_box()
    ue.log('FORT '+name+' '+str(box.min)+' '+str(box.max))


mat=material("M_FortSky")
mat.set_editor_property("shading_model",ue.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided",True)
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



shader("Vesper clouds", """
struct SkyField {
    float hash(float2 p) {
        float3 v=frac(float3(p.xyx)*float3(.1031,.1030,.0973));
        v+=dot(v,v.yzx+33.33);
        return frac((v.x+v.y)*v.z);
    }
    float noise(float2 p) {
        float2 i=floor(p),f=frac(p);
        f=f*f*(3.-2.*f);
        return lerp(lerp(hash(i),hash(i+float2(1,0)),f.x),
                    lerp(hash(i+float2(0,1)),hash(i+1.),f.x),f.y);
    }
};
SkyField s;
float3 d=-normalize(Eye.xyz);
float h=max(.01,d.z);
float2 uv=d.xy*2./(h+.12);
float cloud=.48*s.noise(uv)+.26*s.noise(uv*2.11)+.16*s.noise(uv*4.4)+.07*s.noise(uv*9.)+.03*s.noise(uv*20.);
float light=length(d-normalize(float3(.8,-.52,.29)));
float3 sky=lerp(float3(1.05,.48,.29),float3(.18,.255,.44),smoothstep(.02,.4,h));
sky=lerp(sky,float3(.016,.039,.127),smoothstep(.35,1.,h));
float3 mist=lerp(float3(1.22,.65,.41),float3(.098,.123,.23),smoothstep(.26,.65,cloud));
sky=lerp(sky,mist,smoothstep(.33,.64,cloud)*.84);
return sky+float3(1.,.53,.21)*(.82*exp(-light*4.)+4.*(1.-smoothstep(.039,.042,light)));
""",ue.MaterialProperty.MP_EMISSIVE_COLOR,Eye=node(ue.MaterialExpressionCameraVectorWS,-900,0))
assert editor.save_loaded_asset(mat,False)
ue.log("FORT COMPLETE")
