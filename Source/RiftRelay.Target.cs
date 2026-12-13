using UnrealBuildTool;

public class RiftRelayTarget : TargetRules
{
    public RiftRelayTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("RiftRelay");
    }
}
