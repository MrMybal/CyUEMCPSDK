# C++ development setup. End users receive the prebuilt native runtime with the plugin.
param([string]$SDKRoot=(Join-Path $PSScriptRoot '../../CyMCPSDK'),[string]$CyUIRoot=(Join-Path $PSScriptRoot '../../CyImgui_Interface'))
& "$PSScriptRoot/BuildNative.ps1" -SDKRoot $SDKRoot -CyUIRoot $CyUIRoot
if($LASTEXITCODE){throw 'Native setup failed'}
