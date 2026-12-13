using UnrealBuildTool;

public class RiftRelay : ModuleRules
{
    public RiftRelay(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "AIModule", "SlateCore" });
    }
}
