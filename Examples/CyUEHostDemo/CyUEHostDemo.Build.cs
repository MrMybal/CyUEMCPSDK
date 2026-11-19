using UnrealBuildTool;
public class CyUEHostDemo : ModuleRules
{
    public CyUEHostDemo(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "Json", "UnrealEd", "Slate", "SlateCore", "ToolMenus", "CyUEAssistant", "CyUEMCPCore", "CyUEMCPBridge" });
        string PluginFolder=System.IO.Path.GetFullPath(System.IO.Path.Combine(ModuleDirectory,"../../Plugins"));
        if(System.IO.Directory.Exists(System.IO.Path.Combine(PluginFolder,"NativeAlpha/Source/AlphaAIEditor"))) PrivateDependencyModuleNames.Add("AlphaAIEditor");
        if(System.IO.Directory.Exists(System.IO.Path.Combine(PluginFolder,"NativeBeta/Source/BetaAIEditor"))) PrivateDependencyModuleNames.Add("BetaAIEditor");
    }
}
