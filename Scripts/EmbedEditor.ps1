param(
 [Parameter(Mandatory)][string]$PluginPath,
 [Parameter(Mandatory)][ValidatePattern('^[A-Za-z][A-Za-z0-9_]{1,39}$')][string]$Prefix,
 [ValidatePattern('^[A-Za-z][A-Za-z0-9_]{1,59}$')][string]$ModuleName
)
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
$Reference=Join-Path $Root 'Plugins/CyUEMCPSDK'
$PluginPath=(Resolve-Path -LiteralPath $PluginPath).Path
$Descriptors=@(Get-ChildItem -LiteralPath $PluginPath -Filter '*.uplugin' -File)
if($Descriptors.Count -ne 1){throw 'PluginPath must contain exactly one existing .uplugin.'}
if(!$ModuleName){$ModuleName=$Prefix+'Editor'}
if($Prefix -match '(?i)CyUE' -or $ModuleName -match '(?i)CyUE'){throw 'Choose a unique product prefix instead of the reserved CyUE reference prefix.'}
$OwnerName=$Descriptors[0].BaseName
$Descriptor=Get-Content -LiteralPath $Descriptors[0].FullName -Raw | ConvertFrom-Json
if(!$Descriptor.PSObject.Properties['Modules']){$Descriptor | Add-Member Modules @()}
$Target=[IO.Path]::GetFullPath((Join-Path $PluginPath ('Source/'+$ModuleName)))
$Resource=[IO.Path]::GetFullPath((Join-Path $PluginPath ('Resources/'+$Prefix+'SDK')))
$PluginBoundary=$PluginPath.TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
if(!$Target.StartsWith($PluginBoundary,[StringComparison]::OrdinalIgnoreCase) -or !$Resource.StartsWith($PluginBoundary,[StringComparison]::OrdinalIgnoreCase)){throw 'Output must remain inside the named plugin.'}
if((Test-Path -LiteralPath $Target) -or (Test-Path -LiteralPath $Resource)){throw 'Refusing to replace an existing module/resource tree. Adapt an existing integration rather than duplicating it.'}
foreach($Existing in $Descriptor.Modules){if($Existing.Name -eq $ModuleName){throw 'Module name is already registered.'}}
foreach($Other in Get-ChildItem -LiteralPath (Split-Path $PluginPath -Parent) -Filter '*.uplugin' -File -Recurse){
 $OtherDescriptor=Get-Content -LiteralPath $Other.FullName -Raw | ConvertFrom-Json
 foreach($Entry in $OtherDescriptor.Modules){if($Entry.Name -eq $ModuleName){throw "Module $ModuleName already exists in $($Other.FullName)"}}
}
foreach($ExistingManifest in Get-ChildItem -LiteralPath (Split-Path $PluginPath -Parent) -Filter 'Embedding.json' -File -Recurse){
 $ExistingEmbedding=Get-Content -LiteralPath $ExistingManifest.FullName -Raw | ConvertFrom-Json
 if($ExistingEmbedding.prefix -eq $Prefix){throw "C++/Python prefix $Prefix already exists in $($ExistingManifest.FullName)"}
}
if(!(Test-Path -LiteralPath "$Reference/Resources/Native/Win64/CyUEModel.dll")){throw 'Build Scripts/BuildNative.ps1 first.'}
$Api=$ModuleName.ToUpperInvariant()+'_API'
function Convert-Names([string]$Text){
 $Text=$Text.Replace('FCyNativeRuntime','F'+$Prefix+'NativeRuntime').Replace('FCyAssistantContext','F'+$Prefix+'AssistantContext')
 return $Text.Replace('CyUE',$Prefix).Replace('CYUE',$Prefix.ToUpperInvariant())
}
function Replace-Once([string]$Text,[string]$Pattern,[string]$Replacement){
 $Matches=[regex]::Matches($Text,$Pattern,[Text.RegularExpressions.RegexOptions]::Singleline)
 if($Matches.Count -ne 1){throw "Host adapter changed; expected one match for $Pattern"}
 return [regex]::Replace($Text,$Pattern,$Replacement,[Text.RegularExpressions.RegexOptions]::Singleline)
}
function Remove-DevTests([string]$Text){
 $Lines=[Collections.Generic.List[string]]::new(); $Depth=0
 foreach($Line in ($Text -split '\r?\n')){
  if($Depth -eq 0 -and $Line -match '^\s*#if WITH_DEV_AUTOMATION_TESTS\s*$'){$Depth=1;continue}
  if($Depth -gt 0){
   if($Line -match '^\s*#\s*(if|ifdef|ifndef)\b'){$Depth++}
   elseif($Line -match '^\s*#\s*endif\b'){$Depth--}
   continue
  }
  $Lines.Add($Line)
 }
 if($Depth){throw 'Unbalanced development-test block in host source.'}
 return [string]::Join([Environment]::NewLine,$Lines)
}
$Stage=Join-Path $Root ('Reports/Embed-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path "$Stage/Module/Public","$Stage/Module/Private","$Stage/Resources","$Stage/LICENCES" -Force | Out-Null
$Hashes=[ordered]@{}
foreach($Part in @('CyUEMCPCore','CyUEMCPBridge','CyUEAssistant')){
 foreach($File in Get-ChildItem -LiteralPath "$Reference/Source/$Part" -File -Recurse){
  if($File.Extension -notin @('.h','.cpp','.inl')){continue}
  if($File.Name -like '*Tests.cpp' -or $File.Name -like '*Tests.inl'){continue}
  $Relative=$File.FullName.Substring(("$Reference/Source/$Part").Length+1).Replace('\','/')
  $Text=Remove-DevTests (Get-Content -LiteralPath $File.FullName -Raw)
  if($File.Name -eq 'CyNativeABI.h'){
   # ABI v1 is intentionally shared/guarded; each renamed DLL resolves its own exports.
   [IO.File]::WriteAllText("$Stage/Module/$Relative",$Text,[Text.UTF8Encoding]::new($false)); continue
  }
  if($File.Name -eq 'CyUERegistry.h'){
   $Text=$Text.Replace('class FCyUEMCPCoreModule :','class CYUEMCPCORE_API FCyUEMCPCoreModule :')
   $Text=Replace-Once $Text 'static FCyUEMCPCoreModule& Get\(\)\s*\{.*?return FModuleManager::LoadModuleChecked<FCyUEMCPCoreModule>.*?;\s*\}' 'static FCyUEMCPCoreModule& Get();'
  }
  if($File.Name -eq 'CyUEBridge.h'){$Text=Replace-Once $Text 'static FCyUEBridgeModule& Get\(\)\s*\{.*?return FModuleManager::LoadModuleChecked<FCyUEBridgeModule>.*?;\s*\}' 'static FCyUEBridgeModule& Get();'}
  if($File.Name -eq 'CyUEAssistant.h'){$Text=Replace-Once $Text 'static ICyUEAssistantModule& Get\(\)\s*\{.*?return FModuleManager::LoadModuleChecked<ICyUEAssistantModule>.*?;\s*\}' 'static ICyUEAssistantModule& Get();'}
  $Text=[regex]::Replace($Text,'(?m)^\s*IMPLEMENT_MODULE\([^\r\n]+\)\s*$', '')
  if($File.Name -eq 'CyUERegistry.cpp'){$Text+=[Environment]::NewLine+'FCyUEMCPCoreModule& FCyUEMCPCoreModule::Get() { static FCyUEMCPCoreModule State; return State; }'+[Environment]::NewLine}
  if($File.Name -eq 'CyUEBridge.cpp'){$Text+=[Environment]::NewLine+'FCyUEBridgeModule& FCyUEBridgeModule::Get() { static FCyUEBridgeModule State; return State; }'+[Environment]::NewLine}
  if($File.Name -eq 'CyUEAssistant.cpp'){$Text+=[Environment]::NewLine+'ICyUEAssistantModule& ICyUEAssistantModule::Get() { static FCyUEAssistantModule State; return State; }'+[Environment]::NewLine}
  $Text=$Text.Replace('FindPlugin(TEXT("CyUEMCPSDK"))','FindPlugin(TEXT("__OWNER_PLUGIN__"))')
  $Text=$Text.Replace('IsModuleLoaded(TEXT("CyUEMCPCore"))','IsModuleLoaded(TEXT("'+$ModuleName+'"))')
  foreach($OriginalApi in @('CYUEMCPCORE_API','CYUEMCPBRIDGE_API','CYUEASSISTANT_API')){$Text=$Text.Replace($OriginalApi,$Api)}
  $Text=$Text.Replace('Resources/Native/','Resources/'+$Prefix+'SDK/Native/')
  $Output=Join-Path "$Stage/Module" (Convert-Names $Relative)
  New-Item -ItemType Directory -Path (Split-Path $Output -Parent) -Force | Out-Null
  [IO.File]::WriteAllText($Output,(Convert-Names $Text).Replace('__OWNER_PLUGIN__',$OwnerName),[Text.UTF8Encoding]::new($false))
 }
}
$Facade=@"
#include "$($Prefix)Registry.h"
#include "$($Prefix)Bridge.h"
#include "$($Prefix)Assistant.h"
class F$($ModuleName)Module : public IModuleInterface {
public:
 void StartupModule() override {
  F$($Prefix)MCPCoreModule::Get();
  if(!IsRunningCommandlet()) {
   I$($Prefix)AssistantModule::Get().StartupModule();
   F$($Prefix)BridgeModule::Get().Start();
  }
 }
 void ShutdownModule() override {
  if(!IsRunningCommandlet()) I$($Prefix)AssistantModule::Get().ShutdownModule();
  F$($Prefix)BridgeModule::Get().Stop();
 }
};
IMPLEMENT_MODULE(F$($ModuleName)Module, $ModuleName)
"@
[IO.File]::WriteAllText("$Stage/Module/Private/$($Prefix)Module.cpp",$Facade,[Text.UTF8Encoding]::new($false))
$ReferenceRules=Get-Content -LiteralPath "$Reference/Source/CyUEMCPBridge/CyUEMCPBridge.Build.cs" -Raw
$SpecializedMatch=[regex]::Match($ReferenceRules,'(?s)// BEGIN SPECIALIZED EDITOR BUILD RULES\r?\n(.*?) *// END SPECIALIZED EDITOR BUILD RULES')
if(!$SpecializedMatch.Success){throw 'Missing reference specialized editor build rules.'}
$SpecializedRules=Convert-Names $SpecializedMatch.Groups[1].Value
$BuildRules=@"
using UnrealBuildTool;
using System.IO;
public class $ModuleName : ModuleRules {
 public $ModuleName(ReadOnlyTargetRules Target) : base(Target) {
  PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs; bUseUnity=false;
  PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","Json"});
  PrivateDependencyModuleNames.AddRange(new[]{"UnrealEd","Slate","SlateCore","Projects","DesktopPlatform","ApplicationCore","InputCore","AssetRegistry","RenderCore","RHI","Kismet","KismetCompiler","BlueprintGraph","MainFrame","LevelEditor"});
  ConfigureSpecializedTools(Target);
  if(Target.Version.MajorVersion==4) PrivateDependencyModuleNames.Add("EditorStyle");
  bool HasMaterialEditor=File.Exists(Path.Combine(EngineDirectory,"Source/Editor/MaterialEditor/Public/MaterialEditingLibrary.h"));
  PrivateDefinitions.Add("$($Prefix.ToUpperInvariant())_WITH_MATERIAL_EDITOR="+(HasMaterialEditor?"1":"0"));
  if(HasMaterialEditor) PrivateDependencyModuleNames.Add("MaterialEditor");
  bool HasPython=File.Exists(Path.Combine(EngineDirectory,"Plugins/Experimental/PythonScriptPlugin/Source/PythonScriptPlugin/Public/IPythonScriptPlugin.h"));
  PrivateDefinitions.Add("$($Prefix.ToUpperInvariant())_WITH_ENGINE_PYTHON="+(HasPython?"1":"0"));
  if(HasPython) {PrivateIncludePathModuleNames.Add("PythonScriptPlugin"); DynamicallyLoadedModuleNames.Add("PythonScriptPlugin");}
  bool HasNiagara=File.Exists(Path.Combine(EngineDirectory,"Plugins/FX/Niagara/Source/NiagaraEditor/Public/NiagaraSystemFactoryNew.h")) && !System.Linq.Enumerable.Contains(Target.DisablePlugins,"Niagara");
  if(Target.ProjectFile!=null && File.Exists(Target.ProjectFile.FullName)) HasNiagara &= !System.Text.RegularExpressions.Regex.IsMatch(File.ReadAllText(Target.ProjectFile.FullName),@"\{(?=[^{}]*""Name""\s*:\s*""Niagara"")(?=[^{}]*""Enabled""\s*:\s*false)[^{}]*\}");
  PrivateDefinitions.Add("$($Prefix.ToUpperInvariant())_WITH_NIAGARA="+(HasNiagara?"1":"0"));
  if(HasNiagara) PrivateDependencyModuleNames.AddRange(new[]{"Niagara","NiagaraCore","NiagaraEditor","SlateCore","Sequencer","MovieScene"});
  string Resources=Path.GetFullPath(Path.Combine(ModuleDirectory,"../../Resources/$($Prefix)SDK"));
  if(Directory.Exists(Resources)) foreach(string FilePath in Directory.GetFiles(Resources,"*",SearchOption.AllDirectories)) RuntimeDependencies.Add(FilePath,StagedFileType.NonUFS);
  string Notices=Path.GetFullPath(Path.Combine(ModuleDirectory,"../../LICENCES"));
  if(Directory.Exists(Notices)) foreach(string FilePath in Directory.GetFiles(Notices,"*",SearchOption.AllDirectories)) RuntimeDependencies.Add(FilePath,StagedFileType.NonUFS);
 }
$SpecializedRules
}
"@
[IO.File]::WriteAllText("$Stage/Module/$ModuleName.Build.cs",$BuildRules,[Text.UTF8Encoding]::new($false))
Copy-Item -LiteralPath "$Reference/Resources/Native","$Reference/Resources/Connectors" -Destination "$Stage/Resources" -Recurse
Move-Item -LiteralPath "$Stage/Resources/Native/Win64/CyUEModel.dll" -Destination "$Stage/Resources/Native/Win64/$($Prefix)Model.dll"
Move-Item -LiteralPath "$Stage/Resources/Native/Win64/CyUEMCPRelay.exe" -Destination "$Stage/Resources/Native/Win64/$($Prefix)MCPRelay.exe"
$ConfigWriter=@'
param([Parameter(Mandatory)][string]$EditorConnection,[Parameter(Mandatory)][string]$Output)
$ErrorActionPreference='Stop'
$Connection=(Get-Item -LiteralPath $EditorConnection).FullName
$Relay=Join-Path $PSScriptRoot 'Native/Win64/__PREFIX__MCPRelay.exe'
if(!(Test-Path -LiteralPath $Relay)){throw 'Native relay missing.'}
@{mcpServers=@{__MODULE__=@{command=[IO.Path]::GetFullPath($Relay);args=@('--editor',$Connection)}}} | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $Output -Encoding utf8
Write-Output 'Configuration written without embedding a token.'
'@
[IO.File]::WriteAllText("$Stage/Resources/WriteMCPConfig.ps1",$ConfigWriter.Replace('__PREFIX__',$Prefix).Replace('__MODULE__',$ModuleName),[Text.UTF8Encoding]::new($false))
Copy-Item -Path "$Reference/LICENCES/*" -Destination "$Stage/LICENCES"
foreach($Notice in Get-ChildItem -LiteralPath "$Stage/LICENCES" -File){
 $Existing=Join-Path "$PluginPath/LICENCES" $Notice.Name
 if((Test-Path -LiteralPath $Existing) -and (Get-FileHash -LiteralPath $Existing).Hash -ne (Get-FileHash -LiteralPath $Notice.FullName).Hash){throw "Review existing license notice before updating: $Existing"}
}
foreach($File in Get-ChildItem -LiteralPath "$Stage/Module" -File -Recurse){$Hashes[$File.FullName.Substring(("$Stage/Module/").Length)]=(Get-FileHash -LiteralPath $File.FullName).Hash.ToLowerInvariant()}
@{format='cyue-embedded-editor/1';prefix=$Prefix;module=$ModuleName;plugin=$OwnerName;sourceVersion='0.2.3';files=$Hashes} | ConvertTo-Json -Depth 5 | Set-Content "$Stage/Resources/Embedding.json" -Encoding utf8
$Descriptor.Modules=@($Descriptor.Modules)+@{Name=$ModuleName;Type='Editor';LoadingPhase='PostEngineInit'}
if(!$Descriptor.PSObject.Properties['Plugins']){$Descriptor | Add-Member Plugins @()}
if(!@($Descriptor.Plugins | Where-Object Name -eq 'PythonScriptPlugin').Count){$Descriptor.Plugins=@($Descriptor.Plugins)+@{Name='PythonScriptPlugin';Enabled=$true;Optional=$true}}
if(!@($Descriptor.Plugins | Where-Object Name -eq 'Niagara').Count){$Descriptor.Plugins=@($Descriptor.Plugins)+@{Name='Niagara';Enabled=$true;Optional=$true}}
foreach($FeaturePlugin in @('PCG','Metasound','ControlRig','Cascade','Avalanche','MotionDesign')){
 if(!@($Descriptor.Plugins | Where-Object Name -eq $FeaturePlugin).Count){$Descriptor.Plugins=@($Descriptor.Plugins)+@{Name=$FeaturePlugin;Enabled=$false;Optional=$true}}
}
Copy-Item -LiteralPath $Descriptors[0].FullName -Destination "$Stage/original.uplugin"
New-Item -ItemType Directory -Path "$PluginPath/Source","$PluginPath/Resources","$PluginPath/LICENCES" -Force | Out-Null
# Both absolute directory destinations were checked against PluginBoundary above.
Move-Item -LiteralPath "$Stage/Module" -Destination $Target
Move-Item -LiteralPath "$Stage/Resources" -Destination $Resource
Copy-Item -Path "$Stage/LICENCES/*" -Destination "$PluginPath/LICENCES" -Force
$Filter="$PluginPath/Config/FilterPlugin.ini"
New-Item -ItemType Directory -Path "$PluginPath/Config" -Force | Out-Null
$FilterText=if(Test-Path -LiteralPath $Filter){Get-Content -LiteralPath $Filter -Raw}else{'[FilterPlugin]'+[Environment]::NewLine}
if($FilterText -notmatch '(?m)^\[FilterPlugin\]'){$FilterText+=[Environment]::NewLine+'[FilterPlugin]'+[Environment]::NewLine}
foreach($Rule in @("/Resources/$($Prefix)SDK/...",'/LICENCES/...')){if(!$FilterText.Contains($Rule)){$FilterText+=[Environment]::NewLine+$Rule+[Environment]::NewLine}}
[IO.File]::WriteAllText($Filter,$FilterText,[Text.UTF8Encoding]::new($false))
$Descriptor | ConvertTo-Json -Depth 16 | Set-Content -LiteralPath $Descriptors[0].FullName -Encoding utf8
Write-Output "Embedded one Editor module: $ModuleName; Python class unreal.$($Prefix)EditorTools"
Write-Output "Native library: Resources/$($Prefix)SDK/Native/Win64/$($Prefix)Model.dll"
Write-Output "Descriptor backup and prepared notices: $Stage"
Write-Output 'Existing product tools and CyToolsCore dependencies require project-specific migration; they were preserved.'
