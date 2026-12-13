// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
using UnrealBuildTool;

public class LocalMultimodalLLMEditor : ModuleRules
{
    public LocalMultimodalLLMEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "LocalMultimodalLLM", "AssetRegistry",
            "PropertyEditor", "Slate", "SlateCore", "UnrealEd"
        });
    }
}
