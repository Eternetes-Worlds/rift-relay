"""Unreal 5.9 Python commandlet. See Docs/Armory.md for the two export steps."""
from pathlib import Path
import unreal as ue

dest='/Game/Effects/Armory'
src=Path(ue.Paths.project_saved_dir()).resolve()/'Armory'
tools=ue.AssetToolsHelpers.get_asset_tools()
editor=ue.EditorAssetLibrary
lib=ue.MaterialEditingLibrary
editor.make_directory(dest)
name='M_Armory'
if editor.does_asset_exist(dest+'/'+name):
    mat=ue.load_asset(dest+'/'+name)
    lib.delete_all_material_expressions(mat)
else:
    mat=tools.create_asset(name,dest,ue.Material,ue.MaterialFactoryNew())

uvs={}
for index,label in enumerate(['UV','RG','Finish']):
    uv=lib.create_material_expression(mat,ue.MaterialExpressionTextureCoordinate,-1000,260*index)
    uv.set_editor_property('coordinate_index',index)
    uvs[label]=uv


def output(target,y,expr,scalar=False):
    op=lib.create_material_expression(mat,ue.MaterialExpressionCustom,-440,y)
    args=[]
    for key in uvs:
        pin=ue.CustomInput()
        pin.set_editor_property('input_name',key)
        args.append(pin)
    op.set_editor_property('inputs',args)
    kind=ue.CustomMaterialOutputType
    op.set_editor_property('output_type',kind.CMOT_FLOAT1 if scalar else kind.CMOT_FLOAT3)
    op.set_editor_property('description','Armory '+str(target).split('.')[1].split(':')[0])
    op.set_editor_property('code','float k=round(Finish.y*8); float3 c=float3(RG.xy,Finish.x); '+expr)
    for pin,value in uvs.items():
        assert lib.connect_material_expressions(value,'',op,pin)
    assert lib.connect_material_property(op,'',target)


p=ue.MaterialProperty
output(p.MP_BASE_COLOR,-235,"""
// Short brushed highlights and stippled grips. Fade grain below pixel size.
float2 freq = k==0 ? float2(86,86) : float2(8,156);
float2 v = UV.xy*freq;
float fade = 1.-smoothstep(.2,1.1,max(fwidth(v.x),fwidth(v.y)));
float grain = frac(52.982*frac(dot(floor(v),float2(.06711,.005837))))-.5;
return c*(1.+fade*grain*(k==0 ? .27 : k==1 ? .13 : .028));
""")
output(p.MP_ROUGHNESS,10,'return k==0 ? .64 : k==1 ? .32 : k==2 ? .18 : .31;',True)
output(p.MP_METALLIC,240,'return k==0 ? .06 : k==1 || k==2 ? .62 : .22;',True)
output(p.MP_EMISSIVE_COLOR,460,'return k==4 ? c*2.7 : c*.25;')
assert editor.save_loaded_asset(mat,False)

labels='Edge Eagle EagleSlide EagleMag Pulse PulseBolt PulseMag Prism PrismPump PrismMag Nova NovaRotor NovaCell Med Shield Heart Aegis Core Pad Flash NovaBolt'
for label in labels.split():
    name='SM_'+label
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
    mesh.set_material(0,mat)
    assert editor.save_loaded_asset(mesh,False)
    box=mesh.get_bounding_box()
    ue.log('ARMORY '+name+' '+str(box.min)+' '+str(box.max))
ue.log('ARMORY COMPLETE')
