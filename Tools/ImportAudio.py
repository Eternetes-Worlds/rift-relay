"""Run with the UE PythonScript commandlet after Score.py and SoundDesign.py."""
from pathlib import Path
import unreal as ue

folder = "/Game/Effects"
editor = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
saved = Path(ue.Paths.project_saved_dir()).resolve()
music = ('Afterglow', 'RedHorizon', 'VesperKeep', 'PressureVessel')
effects = ('PulseShot', 'PrismShot', 'NovaShot', 'NovaBoom', 'EagleShot', 'Release',
           'Latch', 'BladeContact', 'GroanOh', 'GroanAh', 'GroanUh')
only_fort = '-FortOnly' in ue.SystemLibrary.get_command_line()
only_rift = '-RiftOnly' in ue.SystemLibrary.get_command_line()
for name in (('PressureVessel',) if only_rift else ('VesperKeep',) if only_fort else music + effects):
    source = saved / (name+'.wav')
    assert source.is_file(), source
    task = ue.AssetImportTask()
    for key, value in {
        'filename': str(source), 'destination_path': folder,
        'automated': True, 'replace_existing': True, 'save': True
    }.items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    clip = ue.load_asset(folder + "/" + name)
    assert clip and task.get_objects(), name
    clip.set_editor_property("looping", name in music)
    assert editor.save_loaded_asset(clip, False)
    ue.log("RR audio " + name + " " + str(clip.get_editor_property("duration")))
