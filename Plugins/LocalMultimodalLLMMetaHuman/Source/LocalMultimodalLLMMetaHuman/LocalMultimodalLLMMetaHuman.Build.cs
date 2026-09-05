using UnrealBuildTool;

public class LocalMultimodalLLMMetaHuman : ModuleRules
{
    public LocalMultimodalLLMMetaHuman(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "LocalMultimodalLLM"
        });

        PrivateDependencyModuleNames.AddRange(new[]
        {
            "LiveLinkInterface",
            // UE 5.8 MetaHuman public headers expose types from these modules.
            "MetaHumanCoreTech",
            "MetaHumanPipelineCore",
            "MetaHumanLocalLiveLinkSource"
        });
    }
}
