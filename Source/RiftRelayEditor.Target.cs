using UnrealBuildTool;

public class RiftRelayEditorTarget : TargetRules
{
    public RiftRelayEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("RiftRelay");
    }
}
