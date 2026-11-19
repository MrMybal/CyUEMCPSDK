param([Parameter(Mandatory)][string]$EngineRoot,[string]$Version='5.3',[string]$BuildRoot=(Join-Path $PSScriptRoot '../Builds/EmbeddedDemo'))
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
$Project=[IO.Path]::GetFullPath((Join-Path $BuildRoot "UE$Version"))
if(Test-Path -LiteralPath "$Project/Plugins/NativeAlpha"){throw 'Use a fresh BuildRoot for a new immutable embedding fixture.'}
& "$PSScriptRoot/Build.ps1" -EngineRoot $EngineRoot -Versions $Version -BuildRoot $BuildRoot -SkipNative
if($LASTEXITCODE){throw 'Reference editor build failed'}
foreach($HostName in @('NativeAlpha','NativeBeta')){
 New-Item -ItemType Directory -Path "$Project/Plugins/$HostName" -Force | Out-Null
 @{FileVersion=3;Version=1;VersionName='1.0';FriendlyName=$HostName;CanContainContent=$false;Modules=@()} | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath "$Project/Plugins/$HostName/$HostName.uplugin" -Encoding utf8
}
& "$PSScriptRoot/EmbedEditor.ps1" -PluginPath "$Project/Plugins/NativeAlpha" -Prefix AlphaAI
& "$PSScriptRoot/EmbedEditor.ps1" -PluginPath "$Project/Plugins/NativeBeta" -Prefix BetaAI
# Rebuild generated host sources after the fixture dependency modules exist.
Copy-Item -Path "$Root/Examples/CyUEHostDemo/*.cs","$Root/Examples/CyUEHostDemo/*.cpp" -Destination "$Project/Source/CyUEHostDemo" -Force
$Descriptor=Get-Content -LiteralPath "$Project/CyUEHost.uproject" -Raw | ConvertFrom-Json
$Descriptor.Plugins=@($Descriptor.Plugins)+@(@{Name='NativeAlpha';Enabled=$true},@{Name='NativeBeta';Enabled=$true})
$Descriptor | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath "$Project/CyUEHost.uproject" -Encoding utf8
& "$EngineRoot/UE_$Version/Engine/Build/BatchFiles/Build.bat" CyUEHostEditor Win64 Development "$Project/CyUEHost.uproject" -WaitMutex -NoHotReloadFromIDE "-Log=$Root/Reports/embedded-ubt-$Version.log"
if($LASTEXITCODE){throw 'Embedded modules build failed'}
Write-Output "Two renamed single Editor modules ready in $Project"
