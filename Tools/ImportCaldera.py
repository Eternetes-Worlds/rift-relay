"""UE PythonScript commandlet. Imports the exported Blender kit without collision."""
from pathlib import Path
import unreal as ue

dest='/Game/Effects/Caldera'
src=Path(ue.Paths.project_saved_dir()).resolve()/'Caldera'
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


mat=material('M_Caldera')
uvs={}
for index,label in enumerate(['UV','RG','Finish']):
    uv=lib.create_material_expression(mat,ue.MaterialExpressionTextureCoordinate,-1000,260*index)
    uv.set_editor_property('coordinate_index',index)
    uvs[label]=uv



for i,name in enumerate(['Deck','Alloy','Scoria','Deck_N','Alloy_N','Scoria_N']):
    label='T_'+name
    task=ue.AssetImportTask()
    for key,val in dict(filename=str(src/(label+'.png')),destination_path=dest,
                        automated=True,replace_existing=True,save=False).items():
        task.set_editor_property(key,val)
    tools.import_asset_tasks([task])
    tex=ue.load_asset(dest+'/'+label)
    assert tex and task.get_objects(),label
    if i>=3:
        tex.set_editor_property('compression_settings',ue.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property('srgb',False)
        tex.set_editor_property('flip_green_channel',True)
    assert editor.save_loaded_asset(tex,False)
    sample=lib.create_material_expression(mat,ue.MaterialExpressionTextureSample,-1120,830+300*i)
    sample.set_editor_property('texture',tex)
    if i>=3:
        sample.set_editor_property('sampler_type',ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    uvs[name]=sample
    ue.log('RIFT '+label)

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
    op.set_editor_property('description','Caldera '+str(target).split('.')[1].split(':')[0])
    op.set_editor_property('code','float k=round(Finish.y*8); float3 c=float3(RG.xy,Finish.x); '+expr)
    for pin,value in pins.items():
        assert lib.connect_material_expressions(value,'',op,pin)
    assert lib.connect_material_property(op,'',target)



p=ue.MaterialProperty
output(p.MP_BASE_COLOR,-235,"""
if(k==1) return Deck.rgb*c;
if(k==2) return Scoria.rgb*c;
if(k==3) return .22*c;
return c*(.45+Alloy.rgb*1.95);
""")
output(p.MP_NORMAL,36,"""
float3 n=k==1 ? Deck_N.rgb : (k==2 ? Scoria_N.rgb : Alloy_N.rgb);
return normalize(float3(n.xy*(k==3 ? .0 : .82),n.z));
""")
output(p.MP_ROUGHNESS,274,'return k==0 ? .31+Alloy.r*.4 : k==1 ? .42+Deck.r*.39 : .83;',True)
output(p.MP_METALLIC,458,'return k==0 ? .53 : k==1 ? .35 : .02;',True)
output(p.MP_EMISSIVE_COLOR,640,'return k==3 ? 3.1*c : k==0 ? .032*c : float3(0,0,0);')
assert editor.save_loaded_asset(mat,False)
metal=mat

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



heat=ue.AssetImportTask()
for key,val in dict(filename=str(src/'T_Magma.png'),destination_path=dest,
                    automated=True,replace_existing=True,save=False).items():
    heat.set_editor_property(key,val)
tools.import_asset_tasks([heat])
tex=ue.load_asset(dest+'/T_Magma')
assert tex and heat.get_objects()
tex.set_editor_property('srgb',True)
assert editor.save_loaded_asset(tex,False)
streams={}
for label in ['Lake','Cascade']:
    mat=material('M_Rift'+label)
    mat.set_editor_property('shading_model',ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided',True)
    texture=node(ue.MaterialExpressionTextureObject,-940,-250)
    texture.set_editor_property('texture',tex)
    # The crust and small convection cells travel at different rates.
    motion='float2 drift=float2(.012,-.018);' if label=='Lake' else 'float2 drift=float2(.002,-.47);'
    shader('Thermal flow',motion+"""
float2 p=Coord.xy;
if(abs(drift.y)<.1) p*=float2(.73,.43);
float t=ClockSec;
float3 b=Texture2DSample(Heat,HeatSampler,p*.63+drift*t).rgb;
float2 advect=(b.gb-.5)*.085;
float3 a=Texture2DSample(Heat,HeatSampler,p+advect+drift*t*.46).rgb;
float3 c=Texture2DSample(Heat,HeatSampler,p*2.9-advect+drift*t*.91).rgb;
float melt=saturate(.78*a.r+.36*b.r+.21*c.r+.064*sin(t*1.5+7*b.g)+.44*abs(drift.y)-.122);
float3 cold=float3(.03,.012,.017)+float3(.12,.07,.07)*a.b;
float3 redhot=lerp(cold,float3(1.7,.044,.002),smoothstep(.055,.37,melt));
float3 orange=lerp(redhot,float3(3.95,.49,.005),smoothstep(.38,.73,melt));
return lerp(orange,float3(5.5,2.2,.19),smoothstep(.74,1.,melt));
""",p.MP_EMISSIVE_COLOR,Coord=node(ue.MaterialExpressionTextureCoordinate,-920,0),
           ClockSec=node(ue.MaterialExpressionTime,-920,200),Heat=texture)
    assert editor.save_loaded_asset(mat,False)
    streams[label]=mat

mat=material('M_RiftEmbers')
mat.set_editor_property('shading_model',ue.MaterialShadingModel.MSM_UNLIT)
seed=node(ue.MaterialExpressionTextureCoordinate,-1000,60)
clock=node(ue.MaterialExpressionTime,-1000,320)
phase="""
float age=frac(Seed.x+Seconds*(.25+.4*Seed.y));
float turn=Seconds*2.7+Seed.y*83.;
"""
shader('Updraft',phase+"""
float height=740.*(age-Seed.x);
return float3(59.*sin(turn),48.*cos(.76*turn),height);
""",p.MP_WORLD_POSITION_OFFSET,Seed=seed,Seconds=clock)
shader('Ember heat',phase+"""
return float3(6.,1.4+.9*cos(turn*2.),.089)*(1.-.96*age*age);
""",p.MP_EMISSIVE_COLOR,Seed=seed,Seconds=clock)
assert editor.save_loaded_asset(mat,False)
streams['Embers']=mat

labels='Deck Wall Gate Vessel Console Case Pier Lip Stair Truss Turbine Mark1 Mark2 Mark3 Drill Pipe Crag Cascade Lake Liner Embers'
for label in labels.split():
    name='SM_Rift'+label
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
    mesh.set_material(0,streams.get(label,metal))
    assert editor.save_loaded_asset(mesh,False)
    box=mesh.get_bounding_box()
    ue.log('RIFT '+name+' '+str(box.min)+' '+str(box.max))


mat=material("M_RiftSky")
mat.set_editor_property("shading_model",ue.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided",True)
shader("Caldera ash", """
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
float3 sky=lerp(float3(1.85,.32,.08),float3(.108,.053,.08),smoothstep(.06,.48,h));
float3 ash=lerp(float3(.81,.196,.059),float3(.039,.042,.063),smoothstep(.24,.69,cloud));
return lerp(sky,ash,.77)+float3(1.5,.26,.04)*exp(-light*3.1);
""",ue.MaterialProperty.MP_EMISSIVE_COLOR,Eye=node(ue.MaterialExpressionCameraVectorWS,-900,0))
assert editor.save_loaded_asset(mat,False)
ue.log("RIFT COMPLETE")
