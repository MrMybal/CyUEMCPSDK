param([Parameter(Mandatory)][string]$EngineRoot,[string]$Version='5.3',[string]$BuildRoot=(Join-Path $PSScriptRoot '../Builds/UE5.3'),[switch]$KeepIntermediates)
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
$Project=[IO.Path]::GetFullPath($BuildRoot)
try {
& "$PSScriptRoot/Build.ps1" -EngineRoot $EngineRoot -Versions $Version -BuildRoot $BuildRoot -SkipNative -KeepIntermediates
if($LASTEXITCODE){throw 'Reference editor build failed'}
foreach($HostName in @('NativeAlpha','NativeBeta')){
 if(Test-Path -LiteralPath "$Project/Plugins/$HostName"){continue}
 New-Item -ItemType Directory -Path "$Project/Plugins/$HostName" -Force | Out-Null
 @{FileVersion=3;Version=1;VersionName='1.0';FriendlyName=$HostName;CanContainContent=$false;Modules=@()} | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath "$Project/Plugins/$HostName/$HostName.uplugin" -Encoding utf8
}
foreach($Pair in @(@('NativeAlpha','AlphaAI'),@('NativeBeta','BetaAI'))){
 $Plugin="$Project/Plugins/$($Pair[0])"; $Module=$Pair[1]+'Editor'; $Manifest="$Plugin/Resources/$($Pair[1])SDK/Embedding.json"
 if(Test-Path -LiteralPath $Manifest){
  $Existing=Get-Content -LiteralPath $Manifest -Raw | ConvertFrom-Json
  foreach($Entry in $Existing.files.PSObject.Properties){if((Get-FileHash -LiteralPath "$Plugin/Source/$Module/$($Entry.Name)").Hash.ToLowerInvariant() -ne $Entry.Value){throw "Existing fixture source changed; review it before reuse: $Module/$($Entry.Name)"}}
  $Resources=Split-Path $Manifest -Parent
  $LegacyRelay=Join-Path $Resources "Native/Win64/$($Pair[1])MCPRelay.exe"
  if(Test-Path -LiteralPath $LegacyRelay -PathType Leaf){Remove-Item -LiteralPath $LegacyRelay -Force}
  Copy-Item -LiteralPath "$PSScriptRoot/WriteMCPConfig.ps1" -Destination $Resources -Force
  Write-Output "Reusing existing $Module fixture. Generated modules require a reviewed source update when the SDK changes."
 } else { & "$PSScriptRoot/EmbedEditor.ps1" -PluginPath $Plugin -Prefix $Pair[1] }
}
# Rebuild generated host sources after the fixture dependency modules exist.
Copy-Item -Path "$Root/Examples/CyUEHostDemo/*.cs","$Root/Examples/CyUEHostDemo/*.cpp","$Root/Examples/CyUEHostDemo/*.h" -Destination "$Project/Source/CyUEHostDemo" -Force
$Descriptor=Get-Content -LiteralPath "$Project/CyUEHost.uproject" -Raw | ConvertFrom-Json
$Descriptor.Plugins=@($Descriptor.Plugins | Where-Object { $_.Name -notin @('NativeAlpha','NativeBeta') })+@(@{Name='NativeAlpha';Enabled=$true},@{Name='NativeBeta';Enabled=$true})
$Descriptor | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath "$Project/CyUEHost.uproject" -Encoding utf8
& "$EngineRoot/UE_$Version/Engine/Build/BatchFiles/Build.bat" CyUEHostEditor Win64 Development "$Project/CyUEHost.uproject" -WaitMutex -NoHotReloadFromIDE "-Log=$Root/Reports/embedded-ubt-$Version.log"
if($LASTEXITCODE){throw 'Embedded modules build failed'}
Write-Output "Two renamed single Editor modules ready in $Project"
} finally { if(!$KeepIntermediates -and (Test-Path -LiteralPath "$Project/CyUEHost.uproject")){ & "$PSScriptRoot/CleanBuild.ps1" -ProjectPath "$Project/CyUEHost.uproject" } }
