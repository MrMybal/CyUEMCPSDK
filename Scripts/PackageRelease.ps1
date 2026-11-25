param([Parameter(Mandatory)][string[]]$Versions,[string]$Output=(Join-Path $PSScriptRoot '../dist/CPPMCP'),[string]$BuildRoot=(Join-Path $PSScriptRoot '../Builds/UE5.3'),[switch]$KeepStage)
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
$Output=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
$BuildRoot=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildRoot)
. "$PSScriptRoot/PluginResources.ps1"
$Names=@('CyUEMCPSDK','CyUEMCP')
if($Versions.Count -ne 1){throw 'Build and package one engine version at a time using the single reused validation project.'}
New-Item -ItemType Directory -Force -Path $Output | Out-Null
foreach($Version in $Versions){
 if($Version -notin @('4.27','5.0','5.1','5.2','5.3','5.4','5.5','5.6','5.7','5.8')){throw "Unsupported target $Version"}
 $BuildRecord=Join-Path $BuildRoot 'BuildValidation.json'
 $Record=if(Test-Path -LiteralPath $BuildRecord){Get-Content -LiteralPath $BuildRecord -Raw | ConvertFrom-Json}
 if(!$Record -or $Record.engine -ne $Version){throw "No successful build record for UE $Version. The validation project is reused; package the matching version before building the next one."}
 $Stage=Join-Path $Output ('stage-UE'+$Version+'-'+[guid]::NewGuid().ToString('N'))
 New-Item -ItemType Directory -Path $Stage | Out-Null
 try {
 $Inventory=[ordered]@{}
 foreach($Name in $Names){
  $Source=Join-Path "$Root/Plugins" $Name
  $Built=Join-Path "$BuildRoot/Plugins" $Name
  $Target=Join-Path $Stage $Name
  $Descriptor=Get-Content -LiteralPath "$Source/$Name.uplugin" -Raw | ConvertFrom-Json
  $BuildDescriptor=Get-Content -LiteralPath "$Built/$Name.uplugin" -Raw | ConvertFrom-Json
  if($BuildDescriptor.VersionName -ne $Descriptor.VersionName){throw "Stale build for UE $Version"}
  $Modules=Get-ChildItem -LiteralPath "$Built/Binaries/Win64" -Filter '*Editor.modules'
  if($Modules.Count -ne 1){throw "No unique built module manifest: UE $Version $Name"}
  $ModuleInfo=Get-Content -LiteralPath $Modules[0].FullName -Raw | ConvertFrom-Json
  if(!$ModuleInfo.BuildId){throw 'Unverified engine build ID'}
  New-Item -ItemType Directory -Path "$Target/Binaries/Win64" -Force | Out-Null
  foreach($Folder in @('Source','Config','LICENCES')){if(Test-Path -LiteralPath "$Source/$Folder"){Copy-Item -LiteralPath "$Source/$Folder" -Destination $Target -Recurse}}
  if(Test-Path -LiteralPath "$Source/Resources"){Copy-PluginResources "$Source/Resources" "$Target/Resources"}
  foreach($File in @("$Name.uplugin",'LICENSE')){Copy-Item -LiteralPath "$Source/$File" -Destination $Target}
  foreach($SourceFile in Get-ChildItem -LiteralPath "$Source/Source" -File -Recurse){
   $Relative=$SourceFile.FullName.Substring($Source.Length+1)
   $BuildFile=Join-Path $Built $Relative
   if(!(Test-Path -LiteralPath $BuildFile) -or (Get-FileHash -LiteralPath $SourceFile.FullName).Hash -ne (Get-FileHash -LiteralPath $BuildFile).Hash){throw "Stale compiled source: UE $Version $Relative"}
  }
  Copy-Item -LiteralPath $Modules[0].FullName -Destination "$Target/Binaries/Win64"
  foreach($Entry in $ModuleInfo.Modules.PSObject.Properties){Copy-Item -LiteralPath (Join-Path "$Built/Binaries/Win64" $Entry.Value) -Destination "$Target/Binaries/Win64"}
 }
 $NativePin=Get-Content -LiteralPath "$Stage/CyUEMCPSDK/Resources/Native/Versions.json" -Raw | ConvertFrom-Json
 if(!$NativePin.sdk_version -or $NativePin.sdk_commit -ne $Record.sdk_commit -or $NativePin.integration_version -ne $Descriptor.VersionName){
  throw 'Package SDK revision or integration version does not match the Unreal build.'
 }
 $Binary=Join-Path $Stage 'CyUEMCPSDK/Source/ThirdParty/CyMCPSDK/Win64/CyUEModel.dll'
 $BuiltBinary=Join-Path $BuildRoot 'Plugins/CyUEMCPSDK/Source/ThirdParty/CyMCPSDK/Win64/CyUEModel.dll'
 $Hash=(Get-FileHash -LiteralPath $Binary).Hash.ToLowerInvariant()
 if($Hash -ne (Get-FileHash -LiteralPath $BuiltBinary).Hash -or $Hash -ne $Record.native_files.'CyUEModel.dll'){throw "Runtime does not match UE $Version validation"}
 foreach($File in Get-ChildItem -LiteralPath $Stage -File -Recurse){
  if($File.Extension -in @('.exe','.msi','.py','.pyc','.pdb') -or $File.Name -eq 'assistant-win64-cp313.zip'){throw "Unsupported payload in package: $($File.Name)"}
  $Relative=$File.FullName.Substring($Stage.Length+1).Replace('\','/')
  $Inventory[$Relative]=(Get-FileHash -LiteralPath $File.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
 }
 @{format='plugin-folders/native-1';engine=$Version;version=$Descriptor.VersionName;sdk_commit=$NativePin.sdk_commit;sdk_version=$NativePin.sdk_version;files=$Inventory} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath "$Stage/validation.json" -Encoding utf8
 $Archive=Join-Path $Output "CyUEMCPSDK-$($Descriptor.VersionName)-UE$Version-Win64.zip"
 if(Test-Path -LiteralPath $Archive){throw "Refusing to replace existing package: $Archive"}
 Compress-Archive -Path "$Stage/*" -DestinationPath $Archive -CompressionLevel Optimal
 Write-Output $Archive
 } finally {
  if(!$KeepStage -and (Test-Path -LiteralPath $Stage)){
   $Resolved=(Resolve-Path -LiteralPath $Stage).Path
   $Boundary=(Resolve-Path -LiteralPath $Output).Path.TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
   if(!$Resolved.StartsWith($Boundary,[StringComparison]::OrdinalIgnoreCase) -or (Get-Item -LiteralPath $Resolved -Force).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)){throw "Unsafe package staging cleanup target: $Resolved"}
   Remove-Item -LiteralPath $Resolved -Recurse -Force
  }
 }
}
