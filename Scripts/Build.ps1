param([string[]]$Versions=@('5.3'),[Parameter(Mandatory=$true)][string]$EngineRoot,[switch]$SkipNative,[string]$BuildRoot,[switch]$DisableNiagara,[switch]$EnableNiagara,[switch]$KeepIntermediates)
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
. "$PSScriptRoot/PluginResources.ps1"
if(!$BuildRoot){$BuildRoot=Join-Path $Root 'Builds/UE5.3'}
if($DisableNiagara -and $EnableNiagara){throw 'Choose only one Niagara override.'}
foreach($Version in $Versions){
 if($Version -notin @('4.27','5.0','5.1','5.2','5.3','5.4','5.5','5.6','5.7','5.8')) { throw "Unsupported engine target: $Version" }
 if(!(Test-Path -LiteralPath "$EngineRoot/UE_$Version/Engine/Build/BatchFiles/Build.bat")) { throw "UE $Version is not installed under EngineRoot. Select installed versions explicitly; see Docs/Compatibility.md." }
}
$Build=[System.IO.Path]::GetFullPath($BuildRoot)
$Boundary=[System.IO.Path]::GetFullPath((Join-Path $Root 'Builds')).TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
if(!$Build.StartsWith($Boundary,[StringComparison]::OrdinalIgnoreCase)){throw 'Validation BuildRoot must be inside this repository Builds directory.'}
if(!$SkipNative){ & "$PSScriptRoot/BuildNative.ps1" }
# Reuse one project even for a multi-engine check; the final requested version remains launchable.
foreach($Version in $Versions){ try {
 # Different engines share this host directory; do not accumulate their DLL/PDB sets.
 $PreviousEngine=''
 if(Test-Path -LiteralPath "$Build/BuildValidation.json"){$PreviousEngine=(Get-Content -LiteralPath "$Build/BuildValidation.json" -Raw | ConvertFrom-Json).engine}
 if($PreviousEngine -and $PreviousEngine -ne $Version){
  $BinaryTargets=@((Join-Path $Build 'Binaries'))
  if(Test-Path -LiteralPath "$Build/Plugins"){foreach($Plugin in Get-ChildItem -LiteralPath "$Build/Plugins" -Directory){$BinaryTargets+=Join-Path $Plugin.FullName 'Binaries'}}
  foreach($Target in $BinaryTargets){if(Test-Path -LiteralPath $Target){$Resolved=(Resolve-Path -LiteralPath $Target).Path; if(!$Resolved.StartsWith($Build.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase) -or (Get-Item -LiteralPath $Resolved -Force).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)){throw "Unsafe old engine binary target: $Resolved"}; Remove-Item -LiteralPath $Resolved -Recurse -Force}}
 }
 if(Test-Path -LiteralPath "$Build/BuildValidation.json"){Remove-Item -LiteralPath "$Build/BuildValidation.json" -Force}
 New-Item -ItemType Directory -Force "$Build\Source\CyUEHost","$Build\Plugins","$Root\Reports" | Out-Null
 foreach($PluginName in @('CyUEMCPSDK','CyUEMCP')) {
  $PluginTarget=Join-Path "$Build\Plugins" $PluginName
  New-Item -ItemType Directory -Force $PluginTarget | Out-Null
  Copy-Item -LiteralPath "$Root\Plugins\$PluginName\$PluginName.uplugin" -Destination $PluginTarget -Force
  foreach($Folder in @('Source','Config','Content','LICENCES')) {
   $PluginSource=Join-Path "$Root\Plugins\$PluginName" $Folder
   if(Test-Path -LiteralPath $PluginSource) { Copy-Item -LiteralPath $PluginSource -Destination $PluginTarget -Recurse -Force }
  }
  $Resources="$Root/Plugins/$PluginName/Resources"
  if(Test-Path -LiteralPath $Resources){Copy-PluginResources $Resources "$PluginTarget/Resources"}
 }
 $LegacyRelay=Join-Path $Build 'Plugins/CyUEMCPSDK/Resources/Native/Win64/CyUEMCPRelay.exe'
 if(Test-Path -LiteralPath $LegacyRelay -PathType Leaf){Remove-Item -LiteralPath $LegacyRelay -Force}
 New-Item -ItemType Directory -Force "$Build/Source/CyUEHostDemo" | Out-Null
 Copy-Item -Path "$Root/Examples/CyUEHostDemo/*.cs","$Root/Examples/CyUEHostDemo/*.cpp","$Root/Examples/CyUEHostDemo/*.h" -Destination "$Build/Source/CyUEHostDemo" -Force
 Copy-Item -LiteralPath "$Root/Examples/CyUEHostDemo/TEST-MANUEL.txt" -Destination $Build -Force
 if(!(Test-Path -LiteralPath "$Build/CyUEHost.uproject")){'{"FileVersion":3,"Modules":[{"Name":"CyUEHost","Type":"Runtime","LoadingPhase":"Default"},{"Name":"CyUEHostDemo","Type":"Editor","LoadingPhase":"PostEngineInit"}],"Plugins":[{"Name":"CyUEMCP","Enabled":true}]}' | Set-Content "$Build\CyUEHost.uproject" -Encoding utf8}
 if($DisableNiagara -or $EnableNiagara) {
  $Descriptor=Get-Content "$Build/CyUEHost.uproject" -Raw | ConvertFrom-Json
  if(!$Descriptor.PSObject.Properties['Plugins']){$Descriptor | Add-Member Plugins @()}
  $Descriptor.Plugins=@($Descriptor.Plugins | Where-Object Name -ne 'Niagara')+@{Name='Niagara';Enabled=![bool]$DisableNiagara}
  $Descriptor | ConvertTo-Json -Depth 16 | Set-Content "$Build/CyUEHost.uproject" -Encoding utf8
 }
 $Editor=if($Version -eq '4.27'){'UE4Editor.exe'}else{'UnrealEditor.exe'}
 '@echo off',('"'+$EngineRoot+'\UE_'+$Version+'\Engine\Binaries\Win64\'+$Editor+'" "%~dp0CyUEHost.uproject" -CyAssistantDemo -NoLiveCoding') | Set-Content -LiteralPath "$Build/Lancer-Demo.cmd" -Encoding ascii
 'using UnrealBuildTool; public class CyUEHost : ModuleRules { public CyUEHost(ReadOnlyTargetRules T):base(T){PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;PublicDependencyModuleNames.Add("Core");}}' | Set-Content "$Build\Source\CyUEHost\CyUEHost.Build.cs"
 '#include "Modules/ModuleManager.h"', 'IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, CyUEHost, "CyUEHost");' | Set-Content "$Build\Source\CyUEHost\CyUEHost.cpp"
 'using UnrealBuildTool; public class CyUEHostEditorTarget : TargetRules {public CyUEHostEditorTarget(TargetInfo T):base(T){Type=TargetType.Editor;DefaultBuildSettings=BuildSettingsVersion.Latest;bOverrideBuildEnvironment=true;AdditionalCompilerArguments="/experimental:deterministic /pathmap:\""+System.IO.Path.GetFullPath(System.IO.Path.Combine(ProjectFile.Directory.FullName,"../.."))+"=CyUEMCPSDK\"";ExtraModuleNames.AddRange(new[]{"CyUEHost","CyUEHostDemo"});}}' | Set-Content "$Build\Source\CyUEHostEditor.Target.cs"
 & "$EngineRoot\UE_$Version\Engine\Build\BatchFiles\Build.bat" CyUEHostEditor Win64 Development "$Build\CyUEHost.uproject" -WaitMutex -NoHotReloadFromIDE "-Log=$Root/Reports/ubt-$Version.log" 2>&1 | Tee-Object "$Root\Reports\build-$Version.log"
 if($LASTEXITCODE){throw "UE $Version build failed"}
 $Native=Join-Path $Build 'Plugins/CyUEMCPSDK/Resources/Native'
 $NativePin=Get-Content -LiteralPath "$Native/Versions.json" -Raw | ConvertFrom-Json
 $Model=Join-Path $Build 'Plugins/CyUEMCPSDK/Source/ThirdParty/CyMCPSDK/Win64/CyUEModel.dll'
 $NativeHashes=[ordered]@{'CyUEModel.dll'=(Get-FileHash -LiteralPath $Model).Hash.ToLowerInvariant()}
 [ordered]@{engine=$Version;engineBuild=(Get-Content -LiteralPath "$EngineRoot/UE_$Version/Engine/Build/Build.version" -Raw | ConvertFrom-Json);sdk_commit=$NativePin.sdk_commit;native_files=$NativeHashes;completedUtc=[DateTime]::UtcNow.ToString('o')} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath "$Build/BuildValidation.json" -Encoding utf8
 } finally {
  if(!$KeepIntermediates -and (Test-Path -LiteralPath "$Build/CyUEHost.uproject")){ & "$PSScriptRoot/CleanBuild.ps1" -ProjectPath "$Build/CyUEHost.uproject" }
 }
}
