using UnrealBuildTool;
public class CyUEMCPBridge : ModuleRules {
 public CyUEMCPBridge(ReadOnlyTargetRules Target) : base(Target) {
  PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
  PublicDependencyModuleNames.AddRange(new string[]{"Core","Json","CyUEMCPCore"});
  PrivateDependencyModuleNames.AddRange(new string[]{"Projects","CoreUObject","Engine","UnrealEd"});
  string Resources=System.IO.Path.GetFullPath(System.IO.Path.Combine(ModuleDirectory,"../../Resources/Native/Win64"));
  if(System.IO.Directory.Exists(Resources)) foreach(string File in System.IO.Directory.GetFiles(Resources)) RuntimeDependencies.Add(File,StagedFileType.NonUFS);
 }
}
