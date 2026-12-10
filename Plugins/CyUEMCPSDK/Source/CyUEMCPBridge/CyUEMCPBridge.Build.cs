using UnrealBuildTool;
public class CyUEMCPBridge : ModuleRules {
 public CyUEMCPBridge(ReadOnlyTargetRules Target) : base(Target) {
  PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs; bUseUnity=false;
  PublicDependencyModuleNames.AddRange(new string[]{"Core","CoreUObject","Engine","Json","CyUEMCPCore"});
  PrivateDependencyModuleNames.AddRange(new string[]{"Projects","UnrealEd","Slate","SlateCore","Settings","AssetRegistry","BlueprintGraph","KismetCompiler"});
  ConfigureSpecializedTools(Target);
  bool HasMaterialEditor=System.IO.File.Exists(System.IO.Path.Combine(EngineDirectory,"Source/Editor/MaterialEditor/Public/MaterialEditingLibrary.h"));
  PrivateDefinitions.Add("CYUE_WITH_MATERIAL_EDITOR="+(HasMaterialEditor?"1":"0"));
  if(HasMaterialEditor) PrivateDependencyModuleNames.Add("MaterialEditor");
  bool HasEnginePython=System.IO.File.Exists(System.IO.Path.Combine(EngineDirectory,"Plugins/Experimental/PythonScriptPlugin/Source/PythonScriptPlugin/Public/IPythonScriptPlugin.h"));
  PrivateDefinitions.Add("CYUE_WITH_ENGINE_PYTHON="+(HasEnginePython?"1":"0"));
  if(HasEnginePython) { PrivateIncludePathModuleNames.Add("PythonScriptPlugin"); DynamicallyLoadedModuleNames.Add("PythonScriptPlugin"); }
  bool HasNiagara=System.IO.File.Exists(System.IO.Path.Combine(EngineDirectory,"Plugins/FX/Niagara/Source/NiagaraEditor/Public/NiagaraSystemFactoryNew.h")) && EditorPluginSelected(Target,"Niagara","FX/Niagara");
  PrivateDefinitions.Add("CYUE_WITH_NIAGARA="+(HasNiagara?"1":"0"));
  if(HasNiagara) PrivateDependencyModuleNames.AddRange(new[]{"Niagara","NiagaraCore","NiagaraEditor","SlateCore","Sequencer","MovieScene","AssetTools"});
  if(Target.Type==TargetType.Editor && (Target.Platform==UnrealTargetPlatform.Win64 || Target.Platform==UnrealTargetPlatform.Linux)) {
   string Relative=Target.Platform==UnrealTargetPlatform.Win64 ? "Win64/CyUEModel.dll" : "Linux/libCyUEModel.so";
   string Native=System.IO.Path.GetFullPath(System.IO.Path.Combine(ModuleDirectory,"../ThirdParty/CyMCPSDK",Relative));
   if(!System.IO.File.Exists(Native)) throw new BuildException("Build and stage the native SDK library for this Editor platform: "+Native);
   RuntimeDependencies.Add(Native,StagedFileType.NonUFS);
   string Insight=System.IO.Path.Combine(System.IO.Path.GetDirectoryName(Native),Target.Platform==UnrealTargetPlatform.Win64 ? "CyInsightLib.dll" : "libCyInsightLib.so");
   if(System.IO.File.Exists(Insight)) RuntimeDependencies.Add(Insight,StagedFileType.NonUFS);
  }
 }

 // BEGIN SPECIALIZED EDITOR BUILD RULES
 private void ConfigureSpecializedTools(ReadOnlyTargetRules Target)
 {
  bool HasAnimGraph = System.IO.File.Exists(System.IO.Path.Combine(EngineDirectory, "Source/Editor/AnimGraph/AnimGraph.Build.cs"));
  bool HasSoundCue = System.IO.File.Exists(System.IO.Path.Combine(EngineDirectory, "Source/Editor/AudioEditor/AudioEditor.Build.cs"));
  bool HasCascade = System.IO.File.Exists(System.IO.Path.Combine(EngineDirectory, "Source/Editor/Cascade/Cascade.Build.cs"))
   || EditorPluginSelected(Target, "Cascade", "FX/Cascade");
  bool HasPCG = Target.Version.MajorVersion >= 5 && Target.Version.MinorVersion >= 2
   && EditorPluginSelected(Target, "PCG", "PCG", "Experimental/PCG");
  bool HasMetaSound = Target.Version.MajorVersion >= 5 && EditorPluginSelected(Target, "Metasound", "Runtime/Metasound");
  bool HasControlRig = EditorPluginSelected(Target, "ControlRig", "Animation/ControlRig", "Experimental/ControlRig");
  bool HasMotionDesign = Target.Version.MajorVersion >= 5 && Target.Version.MinorVersion >= 4
   && (EditorPluginSelected(Target, "Avalanche", "VirtualProduction/Avalanche", "Experimental/Avalanche")
    || EditorPluginSelected(Target, "MotionDesign", "VirtualProduction/MotionDesign", "Experimental/MotionDesign"));

  SetEditorAdapter("ANIM_GRAPH", HasAnimGraph, "AnimGraph", "AnimGraphRuntime");
  SetEditorAdapter("SOUND_CUE", HasSoundCue, "AudioEditor");
  SetEditorAdapter("CASCADE", HasCascade);
  SetEditorAdapter("PCG", HasPCG, "PCG");
  SetEditorAdapter("METASOUND", HasMetaSound, "MetasoundEngine", "MetasoundFrontend", "MetasoundGraphCore");
  if (HasMetaSound && Target.Version.MinorVersion >= 5) PrivateDependencyModuleNames.Add("MetasoundEditor");
  SetEditorAdapter("CONTROL_RIG", HasControlRig, "ControlRig", "ControlRigDeveloper", "RigVM", "RigVMDeveloper");
  SetEditorAdapter("MOTION_DESIGN", HasMotionDesign, "Avalanche", "AvalancheSequence", "LevelSequence", "MovieScene", "MovieSceneTracks");
 }

 private void SetEditorAdapter(string Feature, bool Enabled, params string[] Dependencies)
 {
  PrivateDefinitions.Add("CYUE_WITH_" + Feature + "=" + (Enabled ? "1" : "0"));
  if (Enabled) PrivateDependencyModuleNames.AddRange(Dependencies);
 }

 private bool EditorPluginSelected(ReadOnlyTargetRules Target, string Name, params string[] EngineLocations)
 {
  if (System.Linq.Enumerable.Contains(Target.DisablePlugins, Name, System.StringComparer.OrdinalIgnoreCase)) return false;
  string Descriptor = null;
  foreach (string Location in EngineLocations)
  {
   string Candidate = System.IO.Path.Combine(EngineDirectory, "Plugins", Location, Name + ".uplugin");
   if (System.IO.File.Exists(Candidate)) { Descriptor = Candidate; break; }
  }
  if (Descriptor == null) return false;
  string Project = Target.ProjectFile == null ? "" : System.IO.File.ReadAllText(Target.ProjectFile.FullName);
  if (PluginReference(Project, Name, false)) return false;
  if (PluginReference(Project, Name, true)
   || System.Linq.Enumerable.Contains(Target.EnablePlugins, Name, System.StringComparer.OrdinalIgnoreCase)) return true;

  string Owner = System.IO.Path.GetFullPath(System.IO.Path.Combine(ModuleDirectory, "../.."));
  foreach (string FilePath in System.IO.Directory.GetFiles(Owner, "*.uplugin"))
  {
   string OwnerDescriptor = System.IO.File.ReadAllText(FilePath);
   if (PluginReference(OwnerDescriptor, Name, false)) return false;
   if (PluginReference(OwnerDescriptor, Name, true)) return true;
  }

  if (System.Text.RegularExpressions.Regex.IsMatch(Project, "\"DisableEnginePluginsByDefault\"\\s*:\\s*true",
   System.Text.RegularExpressions.RegexOptions.IgnoreCase)) return false;

  return System.Text.RegularExpressions.Regex.IsMatch(System.IO.File.ReadAllText(Descriptor),
   "\"EnabledByDefault\"\\s*:\\s*true", System.Text.RegularExpressions.RegexOptions.IgnoreCase);
 }

 private static bool PluginReference(string Document, string Name, bool Enabled)
 {
  string Pattern = "\\{(?=[^{}]*\"Name\"\\s*:\\s*\"" + System.Text.RegularExpressions.Regex.Escape(Name)
   + "\")(?=[^{}]*\"Enabled\"\\s*:\\s*" + (Enabled ? "true" : "false") + "\\b)[^{}]*\\}";
  return System.Text.RegularExpressions.Regex.IsMatch(Document, Pattern, System.Text.RegularExpressions.RegexOptions.IgnoreCase);
 }
 // END SPECIALIZED EDITOR BUILD RULES
}
