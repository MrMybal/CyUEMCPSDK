using UnrealBuildTool;
public class CyUEMCPBridge : ModuleRules {
 public CyUEMCPBridge(ReadOnlyTargetRules Target) : base(Target) {
  PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
  PublicDependencyModuleNames.AddRange(new string[]{"Core","CoreUObject","Engine","Json","CyUEMCPCore"});
  PrivateDependencyModuleNames.AddRange(new string[]{"Projects","UnrealEd"});
  bool HasEnginePython=System.IO.File.Exists(System.IO.Path.Combine(EngineDirectory,"Plugins/Experimental/PythonScriptPlugin/Source/PythonScriptPlugin/Public/IPythonScriptPlugin.h"));
  PrivateDefinitions.Add("CYUE_WITH_ENGINE_PYTHON="+(HasEnginePython?"1":"0"));
  if(HasEnginePython) { PrivateIncludePathModuleNames.Add("PythonScriptPlugin"); DynamicallyLoadedModuleNames.Add("PythonScriptPlugin"); }
  string Resources=System.IO.Path.GetFullPath(System.IO.Path.Combine(ModuleDirectory,"../../Resources/Native/Win64"));
  if(System.IO.Directory.Exists(Resources)) foreach(string File in System.IO.Directory.GetFiles(Resources)) RuntimeDependencies.Add(File,StagedFileType.NonUFS);
 }
}
