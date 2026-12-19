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


# Separate texture pairs keep sampling cost constant on the main courtyard.
def paired_material(title,stone,surface):
    mat=material(title)
    uvs={}
    for index,label in enumerate(['UV','RG','Finish']):
        uv=lib.create_material_expression(mat,ue.MaterialExpressionTextureCoordinate,-1000,260*index)
        uv.set_editor_property('coordinate_index',index)
        uvs[label]=uv
    uvs['LocationWS']=lib.create_material_expression(mat,ue.MaterialExpressionWorldPosition,-900,-255)
    for i,name in enumerate(['Rubble','Flagstone','Rubble_N','Flagstone_N']):
        label='T_'+(surface if i%2 else stone)+('_N' if i>=2 else '')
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
        forest='true' if title=='M_FortGrove' else 'false'
        op.set_editor_property('code',f'const bool grove={forest}; float k=round(Finish.y*8); float3 c=float3(RG.xy,Finish.x); '+expr)
        for pin,value in pins.items():
            assert lib.connect_material_expressions(value,'',op,pin)
        assert lib.connect_material_property(op,'',target)

    p=ue.MaterialProperty
    output(p.MP_BASE_COLOR,-235,"""
    float3 rock=Rubble.rgb, flags=Flagstone.rgb;
    float veins=dot(flags,float3(.333,.333,.333));
    float weather=.81+.45*(veins+dot(rock,float3(.333,.333,.333)));
    float3 w=LocationWS.xyz;
    float mottling=sin(.0031*w.x+.0052*w.y+.002*w.z)+.49*sin(.008*w.y-.012*w.x-.003*w.z);
    float lichen=saturate(.34*mottling+1.55*(rock.g-rock.b)+.075);
    float3 variation=lerp(float3(1.05,.994,.945),float3(.75,.91,.72),lichen);
    rock*=variation*(1.+.094*mottling);
    flags*=1.+.066*mottling;
    if(k==0) return c*rock;
    if(k==1) return c*flags;
    if(grove && k==2) {
        // Wet rock and worn pavers share the two existing detail maps.
        float grain=saturate(veins*3.1+rock.r*1.35);
        float strata=abs(sin(.093*w.z+.052*w.x+.027*w.y+grain*3.1));
        float seams=smoothstep(.04,.31,strata);
        float cover=smoothstep(.47,.81,flags.g*2.7+.13*mottling);
        return lerp(c*(.12+grain*.78)*(.52+.48*seams),flags*.76,cover);
    }
    if(k==6) {
        float2 tile=UV*float2(12.,9.);
        tile.x+=.5*fmod(floor(tile.y),2.);
        float2 q=frac(tile);
        float joint=min(min(q.x,1.-q.x),min(q.y,1.-q.y));
        return c*weather*lerp(.54,1.,smoothstep(.0,.075,joint));
    }
    return c*weather*(1.+.067*mottling);
    """)
    output(p.MP_NORMAL,40,"""
    float3 n=k==0 ? Rubble_N.rgb : Flagstone_N.rgb;
    float depth=(k<2 || (grove && k==2)) ? .83 : .16;
    return normalize(float3(n.xy*depth,n.z));
    """)
    sheen='.82' if title=='M_FortGrove' else '.47+.54*Flagstone.r'
    output(p.MP_ROUGHNESS,274,f'return k==3 ? .32 : k==1 ? {sheen} : .78;',True)
    output(p.MP_METALLIC,458,'return k==3 ? .63 : .016;',True)
    glow=1.18 if title=='M_FortCrypt' else 2.85
    output(p.MP_EMISSIVE_COLOR,640,f'return k==4 ? c*{glow} : (k==5 ? c*.13 : float3(0,0,0));')
    assert editor.save_loaded_asset(mat,False)
    return mat

stone=paired_material('M_Fort','Rubble','Flagstone')
wood=paired_material('M_FortGrove','Bark','Moss')
vault=paired_material('M_FortCrypt','Mortar','Vesper')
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
grove_kit='WildFloor Yew Thicket MossBank'.split()
vault_kit='WildGate CryptGate Crypt Shrine Tomb Votive'.split()
assignments={'Court':court,'Flow':spring,'Pier':vault,'Cover':vault}
assignments.update(dict.fromkeys(grove_kit,wood))
assignments.update(dict.fromkeys(vault_kit,vault))
for label in labels.split()+grove_kit+vault_kit:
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
    mesh.set_material(0,assignments.get(label,stone))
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
float h=max(.005,d.z);
float2 uv=d.xy*1.22/(h+.15);
// High cirrus shear east while the low broken cloud bank drifts north.
float2 drift=float2(.032,-.019)*ClockSec;
float2 a=uv+drift;
float2 b=uv*float2(1.09,2.4)-drift*.63;
float high=.52*s.noise(b)+.29*s.noise(b*2.14)+.13*s.noise(b*5.2)+.06*s.noise(b*11.1);
float cloud=.48*s.noise(a)+.25*s.noise(a*2.11-.62*drift)+.145*s.noise(a*4.4)
          +.08*s.noise(a*9.1)+.045*s.noise(a*18.6)+.22*(high-.5)+.047*(s.noise(a*38.)-.5);
float3 sun=normalize(float3(.8,-.52,.265+.047*sin(ClockSec*.024)));
float r=length(d-sun);
float3 warmth=float3(1.,.51,.18);
float3 sky=lerp(float3(1.23,.54,.32),float3(.136,.259,.53),smoothstep(.0,.51,h));
sky=lerp(sky,float3(.019,.035,.126),smoothstep(.39,1.,h));
float halo=exp(-r*4.4);
sky+=warmth*halo*.91;
sky=lerp(sky,float3(.83,.69,.66),smoothstep(.39,.8,high)*.36);
float coverage=smoothstep(.363,.68,cloud)*.94;
float3 cloudTint=lerp(float3(.916,.553,.379),float3(.102,.12,.231),
                       smoothstep(.29,.76,cloud+.21*h));
float rim=saturate(2.7*(cloud-s.noise(a+sun.xy*.076))+.28);
cloudTint+=warmth*(.54*rim+.82*halo)*(1.-.62*coverage);
sky=lerp(sky,cloudTint,coverage);
sky+=warmth*(.74*exp(-r*14.)+5.4*(1.-smoothstep(.035,.038,r)))*(1.-coverage);
float stars=step(.994,s.hash(floor(d.xy*162.)))*(1.-smoothstep(.025,.16,length(frac(d.xy*162.)-.5)));
return sky+stars*.72*smoothstep(.51,.91,h)*(1.-coverage)*(.78+.22*sin(ClockSec*1.3+uv.y*45.));
""",ue.MaterialProperty.MP_EMISSIVE_COLOR,Eye=node(ue.MaterialExpressionCameraVectorWS,-900,0),
    ClockSec=node(ue.MaterialExpressionTime,-900,160))
assert editor.save_loaded_asset(mat,False)
ue.log("FORT COMPLETE")
