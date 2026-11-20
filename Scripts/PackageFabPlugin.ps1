param(
 [Parameter(Mandatory)][string]$PluginPath,
 [Parameter(Mandatory)][string]$EngineRoot,
 [ValidatePattern('^(?:[a-fA-F0-9]{32}|[a-fA-F0-9]{8}(?:-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12})$')][string]$FabId,
 [string]$Output,
 [switch]$ValidateOnly
)
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
$Plugin=(Resolve-Path -LiteralPath $PluginPath).Path
$Engine=(Resolve-Path -LiteralPath $EngineRoot).Path
$UAT=Join-Path $Engine 'Engine/Build/BatchFiles/RunUAT.bat'
if(!(Test-Path -LiteralPath $UAT -PathType Leaf)){throw 'EngineRoot must point to an installed Unreal version.'}
$Version=Get-Content -LiteralPath "$Engine/Engine/Build/Build.version" -Raw | ConvertFrom-Json
$EngineVersion="$($Version.MajorVersion).$($Version.MinorVersion).0"
$Descriptors=@(Get-ChildItem -LiteralPath $Plugin -Filter '*.uplugin' -File)
if($Descriptors.Count -ne 1){throw 'Select the owning plugin folder containing one .uplugin.'}
$Name=$Descriptors[0].BaseName
if($Name -notmatch '^[A-Za-z][A-Za-z0-9_]*$'){throw 'Use a Fab-compatible plugin identifier.'}
$Descriptor=Get-Content -LiteralPath $Descriptors[0].FullName -Raw | ConvertFrom-Json
$Descriptor | Add-Member -NotePropertyName EngineVersion -NotePropertyValue $EngineVersion -Force
if($Descriptor.SupportedTargetPlatforms | Where-Object {$_ -ne 'Win64'}){
 throw 'This package workflow validates the Windows native SDK. Use the Windows submission descriptor.'
}
$Descriptor | Add-Member -NotePropertyName SupportedTargetPlatforms -NotePropertyValue @('Win64') -Force
if($FabId){$Descriptor | Add-Member -NotePropertyName FabURL -NotePropertyValue "com.epicgames.launcher://ue/Fab/product/$FabId" -Force}
if(!$ValidateOnly){
 if($Descriptor.FabURL -notmatch '^com\.epicgames\.launcher://ue/Fab/product/(?:[a-fA-F0-9]{32}|[a-fA-F0-9]{8}(?:-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12})$'){throw 'Supply the real Fab product ID with -FabId, or use -ValidateOnly.'}
 if(!$Output -or [IO.Path]::GetExtension($Output) -ne '.zip'){throw 'Supply the submission .zip path with -Output.'}
 $Output=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
 if(Test-Path -LiteralPath $Output){throw "Choose a new archive path. Archive already exists: $Output"}
}
if(!$Descriptor.Modules){throw 'Fab code plugins require a C++ module.'}
foreach($Module in $Descriptor.Modules){
 if($Module.Name -notmatch '^[A-Za-z][A-Za-z0-9_]*$'){throw 'Use a Fab-compatible module identifier.'}
 foreach($Side in @('Allow','Deny')){
  $Modern="Platform$($Side)List"
  $Legacy=if($Side -eq 'Allow'){'WhitelistPlatforms'}else{'BlacklistPlatforms'}
  $Platforms=$Module.$Modern
  if(!$Platforms){$Platforms=$Module.$Legacy}
  if($Platforms){
   $Key=if($Version.MajorVersion -eq 4){$Legacy}else{$Modern}
   $Module | Add-Member -NotePropertyName $Key -NotePropertyValue @($Platforms) -Force
  }
 }
 if(!$Module.PlatformAllowList -and !$Module.PlatformDenyList -and !$Module.WhitelistPlatforms -and !$Module.BlacklistPlatforms){
  throw "Declare the supported platforms for module $($Module.Name) before submission."
 }
}
$EnginePlugins=@(Get-ChildItem -LiteralPath "$Engine/Engine/Plugins" -Recurse -Filter '*.uplugin' -File |
 ForEach-Object BaseName)
foreach($Dependency in $Descriptor.Plugins){
 if($Dependency.Enabled -and $Dependency.Name -notin $EnginePlugins){
  throw "Enabled dependency $($Dependency.Name) is not supplied by the selected engine."
 }
}
$Manifests=@(Get-ChildItem -LiteralPath "$Plugin/Resources" -Filter 'Embedding.json' -Recurse -File)
if($Manifests.Count -ne 1){throw 'Expected exactly one generated CyUEMCPSDK embedding in this plugin.'}
$Embedding=Get-Content -LiteralPath $Manifests[0].FullName -Raw | ConvertFrom-Json
if($Embedding.plugin -ne $Name -or $Embedding.prefix -notmatch '^[A-Za-z][A-Za-z0-9_]+$'){
 throw 'The embedding metadata must identify the owning plugin.'
}
$NativeLibrary="Source/ThirdParty/$($Embedding.prefix)SDK/Win64/$($Embedding.prefix)Model.dll"
if($Embedding.nativeLibrary -cne $NativeLibrary -or
   (Get-FileHash -LiteralPath "$Plugin/$NativeLibrary").Hash -ne $Embedding.nativeSha256){
 throw 'The native DLL does not match the embedded SDK manifest. Update the embedding.'
}
foreach($Notice in @('CyUEMCPSDK-MIT.txt','CyMCPSDK-MIT.txt','CyUI-MIT.txt','SOURCES-Native.txt')){
 if(!(Test-Path -LiteralPath "$Plugin/LICENCES/$Notice" -PathType Leaf)){throw "Missing redistribution notice: $Notice"}
}
if((Get-FileHash -LiteralPath "$Plugin/LICENCES/CyUEMCPSDK-MIT.txt").Hash -ne (Get-FileHash -LiteralPath "$Root/LICENSE").Hash){
 throw 'Use the complete CyUEMCPSDK MIT notice from the SDK licence.'
}
$Filter=Get-Content -LiteralPath "$Plugin/Config/FilterPlugin.ini" -Raw
$Rules=[regex]::Match($Filter,'(?ims)^\[FilterPlugin\][ \t]*\r?\n(?<rules>.*?)(?=^\[|\z)').Groups['rules'].Value
$ExtraFolders=@(($Rules -split '\r?\n') | ForEach-Object {$_.Trim()} | Where-Object {$_ -match '^/[A-Za-z][A-Za-z0-9_]*/\.\.\.$'} |
 ForEach-Object {($_ -split '/')[1]} | Where-Object {$_ -notin @('Binaries','Build','Intermediate','Saved')})
$Folders=@((@('Source','Config','Content','Resources') + $ExtraFolders) | Select-Object -Unique)
if('LICENCES' -notin $Folders){throw 'Include /LICENCES/... under [FilterPlugin] so automation retains the licences.'}
$Forbidden=@('.exe','.msi')
foreach($Folder in $Folders){
 $Source=Join-Path $Plugin $Folder
 if(!(Test-Path -LiteralPath $Source -PathType Container)){continue}
 if((Get-Item -LiteralPath $Source -Force).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)){
  throw "Package directories must reside in the plugin: $Source"
 }
 foreach($File in Get-ChildItem -LiteralPath $Source -Recurse -Force){
  $Relative=$File.FullName.Substring($Plugin.Length+1).Replace('\','/')
  if($Relative.Length -gt 170){throw "Fab path exceeds 170 characters: $Relative"}
  if($File.Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)){throw "Remove the filesystem link from the package: $Relative"}
  if($File.PSIsContainer){continue}
  if($File.Extension -in $Forbidden){throw "Fab does not allow $Relative in the plugin package."}
  if($File.Extension -eq '.py' -and $Relative -notlike 'Content/Python/*'){
   throw "Place plugin Python scripts under Content/Python: $Relative"
  }
  if($File.Extension -in @('.dll','.lib','.so','.dylib','.a') -and $Relative -notlike 'Source/ThirdParty/*'){
   throw "Place bundled native library $Relative under Source/ThirdParty."
  }
  if($Folder -eq 'Source' -and $Relative -notlike 'Source/ThirdParty/*' -and
     $File.Extension -in @('.cpp','.c','.cc','.cxx','.h','.hpp','.hh','.inl','.cs') -and
     (Get-Content -LiteralPath $File.FullName -Raw) -notmatch '(?im)^\s*(//|/\*|\*)\s*copyright\b.*\b\d{4}\b'){
   throw "Add the publisher copyright notice to $Relative."
  }
 }
}
$Reports=Join-Path $Root 'Reports'
New-Item -ItemType Directory -Path $Reports -Force | Out-Null
$Work=Join-Path $Reports ('FabValidation-'+[guid]::NewGuid().ToString('N'))
$Staged=Join-Path $Work $Name
$Built=Join-Path $Work 'Built'
New-Item -ItemType Directory -Path $Staged -Force | Out-Null
function Normalize-SdkDocumentNames([string]$Directory,[string]$ReferencePattern){
 if(!(Test-Path -LiteralPath $Directory -PathType Container)){return}
 $Names=@{}
 foreach($File in Get-ChildItem -LiteralPath $Directory -Recurse -File){
  if($File.BaseName -notmatch '-'){continue}
  $ValidName=$File.Name.Replace('-','_')
  $Destination=Join-Path $File.DirectoryName $ValidName
  if(Test-Path -LiteralPath $Destination){throw "SDK document name collision: $Destination"}
  $Names[$File.Name]=$ValidName
  Move-Item -LiteralPath $File.FullName -Destination $Destination
 }
 if(!$Names.Count){return}
 foreach($File in Get-ChildItem -LiteralPath $Directory -Recurse -File | Where-Object Name -match $ReferencePattern){
  $Original=[IO.File]::ReadAllText($File.FullName)
  $New=$Original
  foreach($Entry in $Names.GetEnumerator()){$New=$New.Replace($Entry.Key,$Entry.Value)}
  if($New -cne $Original){[IO.File]::WriteAllText($File.FullName,$New,[Text.UTF8Encoding]::new($false))}
 }
}
try {
 foreach($Folder in $Folders){
  $Source=Join-Path $Plugin $Folder
  if(Test-Path -LiteralPath $Source -PathType Container){Copy-Item -LiteralPath $Source -Destination $Staged -Recurse -Force}
 }
 New-Item -ItemType Directory -Path "$Staged/Content" -Force | Out-Null
 foreach($File in @('LICENSE','LICENSE.txt','LICENSE.md','README.md')){
  if(Test-Path -LiteralPath "$Plugin/$File" -PathType Leaf){
   if((Get-Item -LiteralPath "$Plugin/$File" -Force).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)){throw "Remove the filesystem link from the package: $File"}
   Copy-Item -LiteralPath "$Plugin/$File" -Destination $Staged
  }
 }
 $DescriptorPath=Join-Path $Staged "$Name.uplugin"
 [IO.File]::WriteAllText($DescriptorPath,($Descriptor | ConvertTo-Json -Depth 24),[Text.UTF8Encoding]::new($false))
 Normalize-SdkDocumentNames "$Staged/LICENCES" '^SOURCES(?:_Native)?\.txt$'
 Normalize-SdkDocumentNames "$(Split-Path "$Staged/$NativeLibrary" -Parent)/Documentation" '\.(html|css|js|json|md)$|^NOTICE\.txt$'
 foreach($Entry in Get-ChildItem -LiteralPath $Staged -Recurse -Force){
  $Relative=$Entry.FullName.Substring($Staged.Length+1).Replace('\','/')
  if($Entry.PSIsContainer -and $Relative -ceq 'Content/Python/Lib/site-packages'){continue}
  $Stem=if($Entry.PSIsContainer){$Entry.Name}else{$Entry.BaseName -replace '\.(Build|Target)$',''}
  if($Stem -notmatch '^[A-Za-z0-9_]+$'){throw "Fab file naming requires English letters, digits and underscores: $Relative"}
 }
 $Log=Join-Path $Reports ('FabBuild-'+$Name+'-UE'+$EngineVersion+'.log')
 & $UAT BuildPlugin "-Plugin=$DescriptorPath" "-Package=$Built" -Rocket -TargetPlatforms=Win64 *> $Log
 if($LASTEXITCODE){throw "BuildPlugin failed. See $Log."}
 if(Select-String -LiteralPath $Log -Pattern 'Warning: Plugin .+ does not list plugin|\bwarning [A-Z]+\d+:' -Quiet){
  throw "BuildPlugin reported dependency or compiler warnings. See $Log."
 }
 if((Get-FileHash -LiteralPath "$Built/$NativeLibrary").Hash -ne $Embedding.nativeSha256){
  throw 'BuildPlugin did not retain the embedded native DLL.'
 }
 foreach($Notice in Get-ChildItem -LiteralPath "$Staged/LICENCES" -Recurse -File){
  $Relative=$Notice.FullName.Substring($Staged.Length+1)
  if(!(Test-Path -LiteralPath "$Built/$Relative" -PathType Leaf) -or
     (Get-FileHash -LiteralPath "$Built/$Relative").Hash -ne (Get-FileHash -LiteralPath $Notice.FullName).Hash){
   throw "BuildPlugin did not retain the complete notice: $Relative"
  }
 }
 if(Get-ChildItem -LiteralPath $Built -Recurse -File -Force | Where-Object Extension -in $Forbidden){
  throw 'BuildPlugin produced an executable or installer inside the plugin.'
 }
 Add-Type -AssemblyName System.IO.Compression.FileSystem
 $Archive=Join-Path $Work 'Submission.zip'
 [IO.Compression.ZipFile]::CreateFromDirectory($Staged,$Archive,[IO.Compression.CompressionLevel]::Optimal,$true)
 $Zip=[IO.Compression.ZipFile]::OpenRead($Archive)
 try{
  $Entries=@($Zip.Entries | ForEach-Object {$_.FullName.Replace('\','/')})
  if("$Name/$Name.uplugin" -cnotin $Entries -or "$Name/$NativeLibrary" -cnotin $Entries -or
     "$Name/LICENCES/CyUEMCPSDK_MIT.txt" -cnotin $Entries -or
     ($Entries | Where-Object {$_ -match '\.(exe|msi)$' -or !($_.StartsWith("$Name/"))})){
   throw 'Fab submission archive did not match the staged plugin.'
  }
 }finally{$Zip.Dispose()}
 if(!$ValidateOnly){
  New-Item -ItemType Directory -Path (Split-Path $Output -Parent) -Force | Out-Null
  Move-Item -LiteralPath $Archive -Destination $Output
  Write-Output $Output
 }
 Write-Output "Fab package checks passed for $Name on UE $EngineVersion. Build log: $Log"
}finally{
 $Resolved=(Resolve-Path -LiteralPath $Work).Path
 if((Split-Path $Resolved -Parent) -ne (Resolve-Path -LiteralPath $Reports).Path -or
    (Split-Path $Resolved -Leaf) -notmatch '^FabValidation-[a-f0-9]{32}$' -or
    (Get-Item -LiteralPath $Resolved -Force).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)){
  throw "Unsafe Fab validation cleanup path: $Resolved"
 }
 Remove-Item -LiteralPath $Resolved -Recurse -Force
}
