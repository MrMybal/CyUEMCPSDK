// Copyright (c) 2026 Cyberalien. Licensed under MIT.
using UnrealBuildTool;
public class IsolationRuntime : ModuleRules
{
    public IsolationRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.Add("Core");
    }
}
