param(
 [Parameter(Mandatory)][string]$PluginPath,
 [Parameter(Mandatory)][ValidatePattern('^[A-Za-z][A-Za-z0-9_]{1,39}$')][string]$Prefix,
 [ValidatePattern('^[A-Za-z][A-Za-z0-9_]{1,59}$')][string]$ModuleName
)
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
. "$PSScriptRoot/PluginResources.ps1"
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
$ThirdParty=[IO.Path]::GetFullPath((Join-Path $PluginPath "Source/ThirdParty/${Prefix}SDK"))
$PluginBoundary=$PluginPath.TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
foreach($Destination in @($Target,$Resource,$ThirdParty)){
 if(!$Destination.StartsWith($PluginBoundary,[StringComparison]::OrdinalIgnoreCase)){throw 'Output must remain inside the named plugin.'}
 if(Test-Path -LiteralPath $Destination){throw 'Refusing to replace an existing module/resource tree. Adapt an existing integration rather than duplicating it.'}
}
foreach($Existing in $Descriptor.Modules){if($Existing.Name -eq $ModuleName){throw 'Module name is already registered.'}}
foreach($Other in Get-ChildItem -LiteralPath (Split-Path $PluginPath -Parent) -Filter '*.uplugin' -File -Recurse){
 $OtherDescriptor=Get-Content -LiteralPath $Other.FullName -Raw | ConvertFrom-Json
 foreach($Entry in $OtherDescriptor.Modules){if($Entry.Name -eq $ModuleName){throw "Module $ModuleName already exists in $($Other.FullName)"}}
}
foreach($ExistingManifest in Get-ChildItem -LiteralPath (Split-Path $PluginPath -Parent) -Filter 'Embedding.json' -File -Recurse){
 $ExistingEmbedding=Get-Content -LiteralPath $ExistingManifest.FullName -Raw | ConvertFrom-Json
 if($ExistingEmbedding.prefix -eq $Prefix){throw "C++/Python prefix $Prefix already exists in $($ExistingManifest.FullName)"}
}
$ReferenceThirdParty="$Reference/Source/ThirdParty/CyMCPSDK"
if(!(Test-Path -LiteralPath "$ReferenceThirdParty/Win64/CyUEModel.dll")){throw 'Build Scripts/BuildNative.ps1 first.'}
$ReferenceVersion=(Get-Content -LiteralPath "$Reference/CyUEMCPSDK.uplugin" -Raw | ConvertFrom-Json).VersionName
$NativeVersionFile="$Reference/Resources/Native/Versions.json"
$NativeVersion=(Get-Content -LiteralPath $NativeVersionFile -Raw | ConvertFrom-Json).integration_version
if($NativeVersion -ne $ReferenceVersion){throw 'Build Scripts/BuildNative.ps1 for the current integration version first.'}
$NativePlatforms=@('Win64')
if(Test-Path -LiteralPath "$ReferenceThirdParty/Linux/libCyUEModel.so"){
 $LinuxVersion=Get-Content -LiteralPath "$Reference/Resources/Native/Versions_Linux.json" -Raw | ConvertFrom-Json
 $WindowsVersion=Get-Content -LiteralPath $NativeVersionFile -Raw | ConvertFrom-Json
 if($LinuxVersion.integration_version -ne $ReferenceVersion -or $LinuxVersion.sdk_commit -ne $WindowsVersion.sdk_commit -or $LinuxVersion.cyui_commit -ne $WindowsVersion.cyui_commit -or
    $LinuxVersion.library_sha256 -ne (Get-FileHash -LiteralPath "$ReferenceThirdParty/Linux/libCyUEModel.so").Hash){throw 'Rebuild the Linux library for the pinned SDK/CyUI revisions before embedding.'}
 $NativePlatforms+='Linux'
}
$Copyright='// Copyright (c) 2026 Cyberalien. Licensed under MIT. See the SDK notice in LICENCES.'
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
  if($Text -notmatch '(?im)^\s*(//|/\*|\*)\s*copyright\b.*\b\d{4}\b'){$Text=$Copyright+[Environment]::NewLine+$Text}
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
  $Text=$Text.Replace('Source/ThirdParty/CyMCPSDK/',"Source/ThirdParty/${Prefix}SDK/")
  $Output=Join-Path "$Stage/Module" (Convert-Names $Relative)
  New-Item -ItemType Directory -Path (Split-Path $Output -Parent) -Force | Out-Null
  [IO.File]::WriteAllText($Output,(Convert-Names $Text).Replace('__OWNER_PLUGIN__',$OwnerName),[Text.UTF8Encoding]::new($false))
 }
}
$Facade=@"
$Copyright
#include "$($Prefix)Registry.h"
#include "$($Prefix)Bridge.h"
#include "$($Prefix)Assistant.h"
class F$($ModuleName)Module : public IModuleInterface {
public:
 void StartupModule() override {
  F$($Prefix)MCPCoreModule::Get();
  if(!IsRunningCommandlet()) {
   I$($Prefix)AssistantModule::Get().StartupModule();
   F$($Prefix)BridgeModule::Get().StartupModule();
   F$($Prefix)BridgeModule::Get().Start();
  }
 }
 void ShutdownModule() override {
  if(!IsRunningCommandlet()) I$($Prefix)AssistantModule::Get().ShutdownModule();
  F$($Prefix)BridgeModule::Get().ShutdownModule();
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
$Copyright
using UnrealBuildTool;
using System.IO;
public class $ModuleName : ModuleRules {
 public $ModuleName(ReadOnlyTargetRules Target) : base(Target) {
  if(Target.Type!=TargetType.Editor || (Target.Platform!=UnrealTargetPlatform.Win64 && Target.Platform!=UnrealTargetPlatform.Linux))
   throw new BuildException("$ModuleName is an optional Windows/Linux Editor module. Runtime modules must not depend on it.");
  PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs; bUseUnity=false;
  PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","Json"});
  PrivateDependencyModuleNames.AddRange(new[]{"UnrealEd","Slate","SlateCore","Settings","Projects","DesktopPlatform","ApplicationCore","InputCore","AssetRegistry","RenderCore","RHI","Kismet","KismetCompiler","BlueprintGraph","MainFrame","LevelEditor"});
  ConfigureSpecializedTools(Target);
  if(Target.Version.MajorVersion==4) PrivateDependencyModuleNames.Add("EditorStyle");
  bool HasMaterialEditor=File.Exists(Path.Combine(EngineDirectory,"Source/Editor/MaterialEditor/Public/MaterialEditingLibrary.h"));
  PrivateDefinitions.Add("$($Prefix.ToUpperInvariant())_WITH_MATERIAL_EDITOR="+(HasMaterialEditor?"1":"0"));
  if(HasMaterialEditor) PrivateDependencyModuleNames.Add("MaterialEditor");
  bool HasPython=File.Exists(Path.Combine(EngineDirectory,"Plugins/Experimental/PythonScriptPlugin/Source/PythonScriptPlugin/Public/IPythonScriptPlugin.h"));
  PrivateDefinitions.Add("$($Prefix.ToUpperInvariant())_WITH_ENGINE_PYTHON="+(HasPython?"1":"0"));
  if(HasPython) {PrivateIncludePathModuleNames.Add("PythonScriptPlugin"); DynamicallyLoadedModuleNames.Add("PythonScriptPlugin");}
  bool HasNiagara=File.Exists(Path.Combine(EngineDirectory,"Plugins/FX/Niagara/Source/NiagaraEditor/Public/NiagaraSystemFactoryNew.h")) && EditorPluginSelected(Target,"Niagara","FX/Niagara");
  PrivateDefinitions.Add("$($Prefix.ToUpperInvariant())_WITH_NIAGARA="+(HasNiagara?"1":"0"));
  if(HasNiagara) PrivateDependencyModuleNames.AddRange(new[]{"Niagara","NiagaraCore","NiagaraEditor","SlateCore","Sequencer","MovieScene"});
  string Resources=Path.GetFullPath(Path.Combine(ModuleDirectory,"../../Resources/$($Prefix)SDK"));
  string NativeRelative=Target.Platform==UnrealTargetPlatform.Win64 ? "Win64/${Prefix}Model.dll" : "Linux/lib${Prefix}Model.so";
  string Native=Path.GetFullPath(Path.Combine(ModuleDirectory,"../ThirdParty/${Prefix}SDK",NativeRelative));
  if(!File.Exists(Native)) throw new BuildException("Missing native SDK library for this Editor platform: "+Native);
  RuntimeDependencies.Add(Native,StagedFileType.NonUFS);
  string Insight=Path.Combine(Path.GetDirectoryName(Native),Target.Platform==UnrealTargetPlatform.Win64 ? "CyInsightLib.dll" : "libCyInsightLib.so");
  if(File.Exists(Insight)) RuntimeDependencies.Add(Insight,StagedFileType.NonUFS);
  if(Directory.Exists(Resources)) foreach(string FilePath in Directory.GetFiles(Resources,"*",SearchOption.AllDirectories)){
   string Extension=Path.GetExtension(FilePath).ToLowerInvariant();
   if(Extension!=".exe" && Extension!=".msi") RuntimeDependencies.Add(FilePath,StagedFileType.NonUFS);
  }
  string Notices=Path.GetFullPath(Path.Combine(ModuleDirectory,"../../LICENCES"));
  if(Directory.Exists(Notices)) foreach(string FilePath in Directory.GetFiles(Notices,"*",SearchOption.AllDirectories)) RuntimeDependencies.Add(FilePath,StagedFileType.NonUFS);
 }
$SpecializedRules
}
"@
[IO.File]::WriteAllText("$Stage/Module/$ModuleName.Build.cs",$BuildRules,[Text.UTF8Encoding]::new($false))
New-Item -ItemType Directory -Path "$Stage/Resources/Native" -Force | Out-Null
Copy-Item -LiteralPath $NativeVersionFile -Destination "$Stage/Resources/Native"
if('Linux' -in $NativePlatforms){Copy-Item -LiteralPath "$Reference/Resources/Native/Versions_Linux.json" -Destination "$Stage/Resources/Native"}
Copy-PluginResources "$Reference/Resources/Connectors" "$Stage/Resources/Connectors"
Copy-PluginResources $ReferenceThirdParty "$Stage/ThirdParty"
Move-Item -LiteralPath "$Stage/ThirdParty/Win64/CyUEModel.dll" -Destination "$Stage/ThirdParty/Win64/${Prefix}Model.dll"
if('Linux' -in $NativePlatforms){Move-Item -LiteralPath "$Stage/ThirdParty/Linux/libCyUEModel.so" -Destination "$Stage/ThirdParty/Linux/lib${Prefix}Model.so"}
Copy-Item -LiteralPath "$PSScriptRoot/WriteMCPConfig.ps1" -Destination "$Stage/Resources"
Copy-Item -Path "$Reference/LICENCES/*" -Destination "$Stage/LICENCES"
foreach($Notice in Get-ChildItem -LiteralPath "$Stage/LICENCES" -File){
 $Existing=Join-Path "$PluginPath/LICENCES" $Notice.Name
 if((Test-Path -LiteralPath $Existing) -and (Get-FileHash -LiteralPath $Existing).Hash -ne (Get-FileHash -LiteralPath $Notice.FullName).Hash){throw "Review existing license notice before updating: $Existing"}
}
foreach($File in Get-ChildItem -LiteralPath "$Stage/Module" -File -Recurse){$Hashes[$File.FullName.Substring(("$Stage/Module/").Length)]=(Get-FileHash -LiteralPath $File.FullName).Hash.ToLowerInvariant()}
$NativeRelative="Source/ThirdParty/${Prefix}SDK/Win64/${Prefix}Model.dll"
$NativeHash=(Get-FileHash -LiteralPath "$Stage/ThirdParty/Win64/${Prefix}Model.dll").Hash.ToLowerInvariant()
$NativeLibraries=@(@{platform='Win64';path=$NativeRelative;sha256=$NativeHash})
if('Linux' -in $NativePlatforms){$NativeLibraries+=@{platform='Linux';path="Source/ThirdParty/${Prefix}SDK/Linux/lib${Prefix}Model.so";sha256=(Get-FileHash -LiteralPath "$Stage/ThirdParty/Linux/lib${Prefix}Model.so").Hash.ToLowerInvariant()}}
@{format='cyue-embedded-editor/1';prefix=$Prefix;module=$ModuleName;plugin=$OwnerName;sourceVersion=$ReferenceVersion;files=$Hashes;nativeLibrary=$NativeRelative;nativeSha256=$NativeHash;nativeLibraries=$NativeLibraries;nativeTarget='Editor';nativePlatforms=$NativePlatforms} | ConvertTo-Json -Depth 5 | Set-Content "$Stage/Resources/Embedding.json" -Encoding utf8
$Descriptor.Modules=@($Descriptor.Modules)+@{Name=$ModuleName;Type='Editor';LoadingPhase='PostEngineInit';PlatformAllowList=$NativePlatforms;WhitelistPlatforms=$NativePlatforms}
if(!$Descriptor.PSObject.Properties['Plugins']){$Descriptor | Add-Member Plugins @()}
foreach($FeaturePlugin in @('PythonScriptPlugin','Niagara','PCG','Metasound','ControlRig','Cascade','Avalanche','MotionDesign')){
 # Existing product references may be used at runtime; preserve their scopes and settings.
 if(!@($Descriptor.Plugins | Where-Object Name -eq $FeaturePlugin).Count){
  # The single legacy target key is accepted by UE4 and UE5; UE5.8 rejects duplicate enum keys.
  $Descriptor.Plugins=@($Descriptor.Plugins)+@{Name=$FeaturePlugin;Enabled=($FeaturePlugin -in @('PythonScriptPlugin','Niagara'));Optional=$true;PlatformAllowList=$NativePlatforms;WhitelistPlatforms=$NativePlatforms;WhitelistTargets=@('Editor')}
 }
}
Copy-Item -LiteralPath $Descriptors[0].FullName -Destination "$Stage/original.uplugin"
New-Item -ItemType Directory -Path "$PluginPath/Source/ThirdParty","$PluginPath/Resources","$PluginPath/LICENCES" -Force | Out-Null
# Both absolute directory destinations were checked against PluginBoundary above.
Move-Item -LiteralPath "$Stage/Module" -Destination $Target
Move-Item -LiteralPath "$Stage/Resources" -Destination $Resource
Move-Item -LiteralPath "$Stage/ThirdParty" -Destination $ThirdParty
Copy-Item -Path "$Stage/LICENCES/*" -Destination "$PluginPath/LICENCES" -Force
$Filter="$PluginPath/Config/FilterPlugin.ini"
New-Item -ItemType Directory -Path "$PluginPath/Config" -Force | Out-Null
$FilterText=if(Test-Path -LiteralPath $Filter){Get-Content -LiteralPath $Filter -Raw}else{'[FilterPlugin]'+[Environment]::NewLine}
if($FilterText -notmatch '(?m)^\[FilterPlugin\]'){$FilterText+=[Environment]::NewLine+'[FilterPlugin]'+[Environment]::NewLine}
foreach($Rule in @("/Resources/${Prefix}SDK/...","/Source/ThirdParty/${Prefix}SDK/...",'/LICENCES/...','-/.../*.exe','-/.../*.msi')){
 if(!$FilterText.Contains($Rule)){$FilterText+=[Environment]::NewLine+$Rule+[Environment]::NewLine}
}
[IO.File]::WriteAllText($Filter,$FilterText,[Text.UTF8Encoding]::new($false))
$Descriptor | ConvertTo-Json -Depth 16 | Set-Content -LiteralPath $Descriptors[0].FullName -Encoding utf8
Write-Output "Embedded one Editor module: $ModuleName; Python class unreal.$($Prefix)EditorTools"
Write-Output "Native library: $NativeRelative"
Write-Output "Descriptor backup and prepared notices: $Stage"
Write-Output 'Existing product tools and CyToolsCore dependencies require project-specific migration; they were preserved.'
