param(
 [Parameter(Mandatory)][string]$EngineRoot,
 [string[]]$TargetPlatforms=@('Win64','Linux','Android')
)
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
$Work=Join-Path $Root ('Builds/RuntimeIsolation-'+[guid]::NewGuid().ToString('N'))
$Plugin=Join-Path $Work 'Plugins/RuntimeHost'
New-Item -ItemType Directory -Path $Plugin -Force | Out-Null
Copy-Item -Path "$Root/Examples/RuntimeIsolation/*" -Destination $Plugin -Recurse -Force
Copy-Item -LiteralPath "$Root/LICENSE" -Destination "$Plugin/LICENSE"
$DescriptorPath=Join-Path $Plugin 'RuntimeHost.uplugin'
$Original=Get-Content -LiteralPath $DescriptorPath -Raw | ConvertFrom-Json
$RuntimeHashes=@{}
foreach($File in Get-ChildItem -LiteralPath "$Plugin/Source" -Recurse -File){$RuntimeHashes[$File.FullName]=(Get-FileHash -LiteralPath $File.FullName).Hash}
& "$PSScriptRoot/EmbedEditor.ps1" -PluginPath $Plugin -Prefix IsolationAI
$Descriptor=Get-Content -LiteralPath $DescriptorPath -Raw | ConvertFrom-Json
$Embedding=Get-Content -LiteralPath "$Plugin/Resources/IsolationAISDK/Embedding.json" -Raw | ConvertFrom-Json
$EditorPlatforms=$Embedding.nativePlatforms -join ','
if(($Descriptor.SupportedTargetPlatforms | ConvertTo-Json -Compress) -cne ($Original.SupportedTargetPlatforms | ConvertTo-Json -Compress)){throw 'Embedding changed product platforms'}
if(($Descriptor.Modules[0] | ConvertTo-Json -Compress) -cne ($Original.Modules[0] | ConvertTo-Json -Compress)){throw 'Embedding changed the Runtime module'}
if(($Descriptor.Plugins | Where-Object Name -eq 'Niagara' | ConvertTo-Json -Compress) -cne ($Original.Plugins[0] | ConvertTo-Json -Compress)){throw 'Embedding changed an existing product dependency'}
foreach($Entry in $RuntimeHashes.GetEnumerator()){if((Get-FileHash -LiteralPath $Entry.Key).Hash -ne $Entry.Value){throw 'Embedding modified Runtime sources'}}
foreach($Reference in $Descriptor.Plugins | Where-Object Name -ne 'Niagara'){
 $EditorTargets=if($Reference.TargetAllowList){$Reference.TargetAllowList}else{$Reference.WhitelistTargets}
 if(($Reference.PlatformAllowList -join ',') -cne $EditorPlatforms -or ($Reference.WhitelistPlatforms -join ',') -cne $EditorPlatforms -or
    ($EditorTargets -join ',') -cne 'Editor' -or ($Reference.TargetAllowList -and $Reference.WhitelistTargets)){throw 'SDK dependency escaped its Editor platform scope or duplicated target keys'}
}
$GoodDescriptor=[IO.File]::ReadAllBytes($DescriptorPath)
function Expect-PackageRejection([string]$Expected){
 try {
  & "$PSScriptRoot/PackageFabPlugin.ps1" -PluginPath $Plugin -EngineRoot $EngineRoot -TargetPlatforms $TargetPlatforms -ValidateOnly
 } catch {
  if($_.Exception.Message -notlike "*$Expected*"){throw}
  return
 }
 throw "Packaging accepted an unsafe embedding: $Expected"
}
try {
 $Descriptor.Modules[1].Type='Runtime'
 $Descriptor | ConvertTo-Json -Depth 24 | Set-Content -LiteralPath $DescriptorPath -Encoding utf8
 Expect-PackageRejection 'never a Runtime module'
 $Descriptor.Modules[1].Type='Editor'
 $Descriptor.Modules[1].PlatformAllowList=@('Win64','Linux','Android')
 $Descriptor | ConvertTo-Json -Depth 24 | Set-Content -LiteralPath $DescriptorPath -Encoding utf8
 Expect-PackageRejection 'restricted to the native platforms'
} finally {[IO.File]::WriteAllBytes($DescriptorPath,$GoodDescriptor)}
$PreviousReports=@(Get-ChildItem -LiteralPath "$Root/Reports" -Filter 'FabValidation-RuntimeHost-*.json' -File | ForEach-Object FullName)
& "$PSScriptRoot/PackageFabPlugin.ps1" -PluginPath $Plugin -EngineRoot $EngineRoot -TargetPlatforms $TargetPlatforms -ValidateOnly
$NewReports=@(Get-ChildItem -LiteralPath "$Root/Reports" -Filter 'FabValidation-RuntimeHost-*.json' -File | Where-Object FullName -notin $PreviousReports)
if($NewReports.Count -ne 1){throw 'Expected one actual BuildPlugin validation report'}
$Report=Get-Content -LiteralPath $NewReports[0].FullName -Raw | ConvertFrom-Json
foreach($Platform in $TargetPlatforms){
 foreach($Configuration in @('Development','Shipping')){
  if(!@($Report.runtimeBuilds | Where-Object {$_.platform -eq $Platform -and $_.configuration -eq $Configuration -and $_.editorSdkExcluded}).Count){throw "Missing real Runtime build: $Platform $Configuration"}
 }
}
if((Get-FileHash -LiteralPath $DescriptorPath).Hash -ne [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($GoodDescriptor)).Replace('-','')){throw 'Packaging modified the product descriptor'}
$Result=Join-Path $Root ('Reports/EditorIsolation-UE'+$Report.engine+'.json')
@{engine=$Report.engine;targetPlatforms=$TargetPlatforms;runtimeBuilds=$Report.runtimeBuilds;runtimeSourcesPreserved=$true;productPlatformsPreserved=$true;existingDependenciesPreserved=$true;newDependenciesEditorOnly=$true;unsafeRuntimeRejected=$true;unsafePlatformRejected=$true;sourcePlugin=$Plugin;fabValidation=$NewReports[0].FullName} | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $Result -Encoding utf8
Write-Output "Editor/Runtime isolation passed. Report: $Result"
