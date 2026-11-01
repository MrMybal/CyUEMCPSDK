param([Parameter(Mandatory=$true)][string]$Project,[string]$Version)
$ErrorActionPreference='Stop'
$Root=$PSScriptRoot
$Info=Get-Content -LiteralPath (Join-Path $Root 'release.json') -Raw | ConvertFrom-Json
$ProjectFile=Get-Item -LiteralPath $Project
if($ProjectFile.Extension -ne '.uproject'){throw 'Select an existing .uproject file.'}
if(!$Version){
 $Association=(Get-Content -LiteralPath $ProjectFile.FullName -Raw | ConvertFrom-Json).EngineAssociation
 if($Association -match '^(4\.27|5\.[0-8])(?:\.|$)'){$Version=$Matches[1]}
}
if($Version -notin $Info.binaryVersions){throw "Choose a version supplied in this archive: $($Info.binaryVersions -join ', '). Source-only targets need a local C++ build."}
function Resolve-PackagePath([string]$Relative){
 $Result=[IO.Path]::GetFullPath((Join-Path $Root $Relative))
 $Prefix=[IO.Path]::GetFullPath($Root).TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
 if(!$Result.StartsWith($Prefix,[StringComparison]::OrdinalIgnoreCase)){throw 'Unsafe package inventory path.'}
 return $Result
}
function Get-PayloadHash([string]$Path){
 $Stream=[IO.File]::OpenRead($Path);$SHA=[Security.Cryptography.SHA256]::Create()
 try{return [BitConverter]::ToString($SHA.ComputeHash($Stream)).Replace('-','').ToLowerInvariant()}
 finally{$Stream.Dispose();$SHA.Dispose()}
}
# Verify the complete selected payload before copying anything into the project.
foreach($Entry in $Info.files.PSObject.Properties){
 if($Entry.Name.StartsWith('Common/') -or $Entry.Name.StartsWith("Binaries/UE$Version/")){
  $File=Resolve-PackagePath $Entry.Name
  if(!(Test-Path -LiteralPath $File) -or (Get-PayloadHash $File) -ne $Entry.Value){throw "Package verification failed: $($Entry.Name)"}
 }
}
foreach($Folder in @('Common/Plugins',"Binaries/UE$Version/Plugins")){
 foreach($File in Get-ChildItem -LiteralPath (Join-Path $Root $Folder) -Recurse -File -Force){
  $Relative=$File.FullName.Substring($Root.TrimEnd('\','/').Length+1).Replace('\','/')
  if(!$Info.files.PSObject.Properties[$Relative]){throw "Unexpected package payload: $Relative"}
 }
}
$Plugins=Join-Path $ProjectFile.Directory.FullName 'Plugins'
foreach($Name in @('CyUEMCPSDK','CyUEMCP')){
 if(Test-Path -LiteralPath (Join-Path $Plugins $Name)){throw "$Name already exists. Back up the existing integration and update it explicitly; this installer never overwrites it."}
}
New-Item -ItemType Directory -Force -Path $Plugins | Out-Null
$Stage=Join-Path $Plugins ('.cyue-install-'+[guid]::NewGuid().ToString('N'))
$Created=@()
try{
 New-Item -ItemType Directory -Path $Stage | Out-Null
 foreach($Name in @('CyUEMCPSDK','CyUEMCP')){
  Copy-Item -LiteralPath (Join-Path $Root "Common/Plugins/$Name") -Destination $Stage -Recurse
  Copy-Item -LiteralPath (Join-Path $Root "Binaries/UE$Version/Plugins/$Name/Binaries") -Destination (Join-Path $Stage $Name) -Recurse
 }
 foreach($Name in @('CyUEMCPSDK','CyUEMCP')){
  $Destination=Join-Path $Plugins $Name
  Move-Item -LiteralPath (Join-Path $Stage $Name) -Destination $Destination
  $Created+=$Destination
 }
}catch{
 foreach($Path in $Created){
  $Checked=[IO.Path]::GetFullPath($Path)
  if([IO.Path]::GetDirectoryName($Checked) -ne [IO.Path]::GetFullPath($Plugins)){throw 'Unexpected installation rollback path.'}
  Remove-Item -LiteralPath $Checked -Recurse -Force
 }
 throw
}finally{
 if([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($Stage)) -eq [IO.Path]::GetFullPath($Plugins) -and (Test-Path -LiteralPath $Stage)){Remove-Item -LiteralPath $Stage -Recurse -Force}
}
Write-Output "Installed CyUEMCPSDK $($Info.version) for UE $Version. Enable CyUEMCP in Unreal's Plugins window and restart."
Write-Output 'The assistant is optional. Open it through your plugin integration; see Docs/AssistantContexts.md.'
Write-Output 'For external MCP clients, install the bundled runtime explicitly and use Scripts/WriteMCPConfig.ps1.'
