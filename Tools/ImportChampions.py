"""Unreal 5.9 PythonScript commandlet. Run after Champions.py export, with Interchange FBX off."""
from pathlib import Path
import unreal as ue

path='/Game/Effects/Champions'
src=Path(ue.Paths.project_saved_dir()).resolve()/'Champions'
tools=ue.AssetToolsHelpers.get_asset_tools()
editor=ue.EditorAssetLibrary
lib=ue.MaterialEditingLibrary
editor.make_directory(path)
name='M_Enamel'
if editor.does_asset_exist(path+'/'+name):
    mat=ue.load_asset(path+'/'+name)
    lib.delete_all_material_expressions(mat)
else:
    mat=tools.create_asset(name,path,ue.Material,ue.MaterialFactoryNew())
mat.set_editor_property('used_with_skeletal_mesh',True)


def node(cls,x,y):
    return lib.create_material_expression(mat,cls,x,y)


rg=node(ue.MaterialExpressionTextureCoordinate,-1000,0)
bf=node(ue.MaterialExpressionTextureCoordinate,-1000,240)
bf.set_editor_property('coordinate_index',1)
tint=node(ue.MaterialExpressionVectorParameter,-1000,460)
tint.set_editor_property('parameter_name','Signal')
tint.set_editor_property('default_value',ue.LinearColor(.05,.7,.95,1))


def output(target,y,body,scalar=False):
    op=node(ue.MaterialExpressionCustom,-470,y)
    args=[]
    for key in ('RG','Finish','Team'):
        pin=ue.CustomInput()
        pin.set_editor_property('input_name',key)
        args.append(pin)
    op.set_editor_property('inputs',args)
    kind=ue.CustomMaterialOutputType
    op.set_editor_property('output_type',kind.CMOT_FLOAT1 if scalar else kind.CMOT_FLOAT3)
    op.set_editor_property('description','Enamel • '+str(target).split('.')[1].split(':')[0])
    op.set_editor_property('code','float k = round(Finish.y*8); float3 c = float3(RG.xy,Finish.x); '+body)
    for pin,value in zip(('RG','Finish','Team'),(rg,bf,tint)):
        assert lib.connect_material_expressions(value,'',op,pin)
    assert lib.connect_material_property(op,'',target)


p=ue.MaterialProperty
output(p.MP_BASE_COLOR,-220,'return k>=5 ? saturate(Team.rgb) : c;')
output(p.MP_ROUGHNESS,10,'return k==0 ? .66 : k==2 ? .18 : .34;',True)
output(p.MP_METALLIC,240,'return k==0 ? .05 : k==1 || k==2 ? .62 : .22;',True)
# Keep dark enamel legible in the unlit corners of every arena.
output(p.MP_EMISSIVE_COLOR,460,'return k==6 ? Team.rgb*1.6 : k==5 ? Team.rgb*.42 : k==4 ? c*2.7 : c*.24;')
assert editor.save_loaded_asset(mat,False)
shared=path+'/Rig'
skeleton=ue.load_asset(shared) if editor.does_asset_exist(shared) else None
for hero in ['Kite','Echo','Twin','Asher','Roll']:
    label='SK_'+hero
    fbx=src/(label+'.fbx')
    assert fbx.exists()
    opt=ue.FbxImportUI()
    for key,val in dict(automated_import_should_detect_type=False,import_mesh=True,import_as_skeletal=True,
                        mesh_type_to_import=ue.FBXImportType.FBXIT_SKELETAL_MESH,import_animations=False,
                        create_physics_asset=False,import_textures=False,import_materials=False).items():
        opt.set_editor_property(key,val)
    if skeleton:
        opt.set_editor_property('skeleton',skeleton)
    sub=opt.get_editor_property('skeletal_mesh_import_data')
    sub.set_editor_property('normal_import_method',ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    sub.set_editor_property('convert_scene',True)
    sub.set_editor_property('convert_scene_unit',True)
    task=ue.AssetImportTask()
    for key,val in dict(filename=str(fbx),destination_path=path,destination_name=label,automated=True,
                        replace_existing=True,save=False,options=opt,factory=ue.FbxFactory()).items():
        task.set_editor_property(key,val)
    tools.import_asset_tasks([task])
    mesh=ue.load_asset(path+'/'+label)
    assert mesh and task.get_objects(),label
    if not skeleton:
        skeleton=mesh.get_editor_property('skeleton')
        assert editor.rename_loaded_asset(skeleton,shared)
    slots=mesh.get_editor_property('materials')
    assert len(slots)==1
    entry=slots[0].copy()
    entry.set_editor_property('material_interface',mat)
    mesh.set_editor_property('materials',[entry])
    assert editor.save_loaded_asset(mesh,False)
    ue.log('CHAMPION '+hero+' '+mesh.get_name()+' '+str(mesh.get_editor_property('skeleton')))
assert editor.save_loaded_asset(skeleton,False)
