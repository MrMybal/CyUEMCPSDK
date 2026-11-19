param([string[]]$Versions=@('4.27','5.0','5.1','5.2','5.3','5.4','5.5','5.6','5.7','5.8'),[Parameter(Mandatory=$true)][string]$EngineRoot,[switch]$SkipNative,[string]$BuildRoot=(Join-Path $PSScriptRoot '../Builds'))
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
if(!$SkipNative){ & "$PSScriptRoot/BuildNative.ps1" }
foreach($Version in $Versions){
 if($Version -notin @('4.27','5.0','5.1','5.2','5.3','5.4','5.5','5.6','5.7','5.8')) { throw "Unsupported engine target: $Version" }
 if(!(Test-Path -LiteralPath "$EngineRoot/UE_$Version/Engine/Build/BatchFiles/Build.bat")) { throw "UE $Version is not installed under EngineRoot. Select installed versions explicitly; see Docs/Compatibility.md." }
 $Build=[System.IO.Path]::GetFullPath((Join-Path $BuildRoot "UE$Version"))
 New-Item -ItemType Directory -Force "$Build\Source\CyUEHost","$Build\Plugins","$Root\Reports" | Out-Null
 foreach($PluginName in @('CyUEMCPSDK','CyUEMCP')) {
  $PluginTarget=Join-Path "$Build\Plugins" $PluginName
  New-Item -ItemType Directory -Force $PluginTarget | Out-Null
  Copy-Item -LiteralPath "$Root\Plugins\$PluginName\$PluginName.uplugin" -Destination $PluginTarget -Force
  foreach($Folder in @('Source','Resources','Config','Content','LICENCES')) {
   $PluginSource=Join-Path "$Root\Plugins\$PluginName" $Folder
   if(Test-Path -LiteralPath $PluginSource) { Copy-Item -LiteralPath $PluginSource -Destination $PluginTarget -Recurse -Force }
  }
 }
 New-Item -ItemType Directory -Force "$Build/Source/CyUEHostDemo" | Out-Null
 Copy-Item -Path "$Root/Examples/CyUEHostDemo/*.cs","$Root/Examples/CyUEHostDemo/*.cpp" -Destination "$Build/Source/CyUEHostDemo" -Force
 Copy-Item -LiteralPath "$Root/Examples/CyUEHostDemo/TEST-MANUEL.txt" -Destination $Build -Force
 '{"FileVersion":3,"Modules":[{"Name":"CyUEHost","Type":"Runtime","LoadingPhase":"Default"},{"Name":"CyUEHostDemo","Type":"Editor","LoadingPhase":"PostEngineInit"}],"Plugins":[{"Name":"CyUEMCP","Enabled":true}]}' | Set-Content "$Build\CyUEHost.uproject" -Encoding utf8
 $Editor=if($Version -eq '4.27'){'UE4Editor.exe'}else{'UnrealEditor.exe'}
 '@echo off',('"'+$EngineRoot+'\UE_'+$Version+'\Engine\Binaries\Win64\'+$Editor+'" "%~dp0CyUEHost.uproject" -CyAssistantDemo -NoLiveCoding') | Set-Content -LiteralPath "$Build/Lancer-Demo.cmd" -Encoding ascii
 'using UnrealBuildTool; public class CyUEHost : ModuleRules { public CyUEHost(ReadOnlyTargetRules T):base(T){PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;PublicDependencyModuleNames.Add("Core");}}' | Set-Content "$Build\Source\CyUEHost\CyUEHost.Build.cs"
 '#include "Modules/ModuleManager.h"', 'IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, CyUEHost, "CyUEHost");' | Set-Content "$Build\Source\CyUEHost\CyUEHost.cpp"
 'using UnrealBuildTool; public class CyUEHostEditorTarget : TargetRules {public CyUEHostEditorTarget(TargetInfo T):base(T){Type=TargetType.Editor;DefaultBuildSettings=BuildSettingsVersion.Latest;bOverrideBuildEnvironment=true;AdditionalCompilerArguments="/experimental:deterministic /pathmap:\""+System.IO.Path.GetFullPath(System.IO.Path.Combine(ProjectFile.Directory.FullName,"../.."))+"=CyUEMCPSDK\"";ExtraModuleNames.AddRange(new[]{"CyUEHost","CyUEHostDemo"});}}' | Set-Content "$Build\Source\CyUEHostEditor.Target.cs"
 & "$EngineRoot\UE_$Version\Engine\Build\BatchFiles\Build.bat" CyUEHostEditor Win64 Development "$Build\CyUEHost.uproject" -WaitMutex -NoHotReloadFromIDE "-Log=$Root/Reports/ubt-$Version.log" 2>&1 | Tee-Object "$Root\Reports\build-$Version.log"
 if($LASTEXITCODE){throw "UE $Version build failed"}
}
