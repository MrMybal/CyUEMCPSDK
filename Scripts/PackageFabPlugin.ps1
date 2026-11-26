param(
 [Parameter(Mandatory)][string]$PluginPath,
 [Parameter(Mandatory)][string]$EngineRoot,
 [ValidatePattern('^(?:[a-fA-F0-9]{32}|[a-fA-F0-9]{8}(?:-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12})$')][string]$FabId,
 [string]$Output,
 [ValidatePattern('^[A-Za-z][A-Za-z0-9]*$')][string[]]$TargetPlatforms,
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
# The owning product's platform declarations are independent of its optional Editor SDK.
if(!$TargetPlatforms){
 if($Descriptor.SupportedTargetPlatforms){$TargetPlatforms=@($Descriptor.SupportedTargetPlatforms)}
 else {
  $ModulePlatforms=@(foreach($Module in $Descriptor.Modules){
   if($Module.PlatformAllowList){$Module.PlatformAllowList}
   elseif($Module.WhitelistPlatforms){$Module.WhitelistPlatforms}
   else {throw 'Supply -TargetPlatforms when a module has no finite platform allow list.'}
  })
  $TargetPlatforms=@($ModulePlatforms | Select-Object -Unique)
 }
}
$TargetPlatforms=@($TargetPlatforms | Select-Object -Unique)
if(!$TargetPlatforms.Count){throw 'Select at least one target platform to validate.'}
if(@($TargetPlatforms | Where-Object {$_ -notmatch '^[A-Za-z][A-Za-z0-9]*$'}).Count){throw 'Use Unreal target platform identifiers.'}
if($Descriptor.SupportedTargetPlatforms -and @($TargetPlatforms | Where-Object {$_ -notin $Descriptor.SupportedTargetPlatforms}).Count){
 throw 'Requested target platforms must belong to the owning plugin SupportedTargetPlatforms.'
}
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
  $Rule=$Module.PSObject.Properties[$Modern]
  if(!$Rule -or $null -eq $Rule.Value){$Rule=$Module.PSObject.Properties[$Legacy]}
  if($Rule -and $null -ne $Rule.Value){
   $Key=if($Version.MajorVersion -eq 4){$Legacy}else{$Modern}
   $Module | Add-Member -NotePropertyName $Key -NotePropertyValue @($Rule.Value) -Force
  }
 }
}
# Enum allow/deny fields cannot have both spellings on UE5.8. Normalize only the
# staged descriptor, preserving the original scopes and the owning source file.
foreach($Entry in @($Descriptor.Modules)+@($Descriptor.Plugins)){
 foreach($Pair in @(@('TargetAllowList','WhitelistTargets'),@('TargetDenyList','BlacklistTargets'),@('TargetConfigurationAllowList','WhitelistTargetConfigurations'),@('TargetConfigurationDenyList','BlacklistTargetConfigurations'))){
  $Modern=$Entry.PSObject.Properties[$Pair[0]];$Legacy=$Entry.PSObject.Properties[$Pair[1]]
  if($Modern -and $Legacy -and (($Modern.Value | ConvertTo-Json -Compress) -cne ($Legacy.Value | ConvertTo-Json -Compress))){throw "Conflicting target filters on $($Entry.Name): $($Pair -join ', ')"}
  $Rule=if($Modern){$Modern}else{$Legacy}
  if($Rule){
   $Values=@($Rule.Value)
   $Entry.PSObject.Properties.Remove($Pair[0]);$Entry.PSObject.Properties.Remove($Pair[1])
   $Key=if($Version.MajorVersion -eq 4){$Pair[1]}else{$Pair[0]}
   $Entry | Add-Member -NotePropertyName $Key -NotePropertyValue $Values
  }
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
$EditorModules=@($Descriptor.Modules | Where-Object Name -eq $Embedding.module)
if($EditorModules.Count -ne 1 -or $EditorModules[0].Type -cne 'Editor'){
 throw 'The embedded SDK must belong to exactly one Editor module, never a Runtime module.'
}
$EditorModule=$EditorModules[0]
$NativePlatforms=@($Embedding.nativePlatforms)
if(!$NativePlatforms.Count -or 'Win64' -notin $NativePlatforms -or @($NativePlatforms | Where-Object {$_ -notin @('Win64','Linux')}).Count -or
   @($NativePlatforms | Select-Object -Unique).Count -ne $NativePlatforms.Count -or $Embedding.nativeTarget -cne 'Editor'){
 throw 'The embedded SDK must declare supported Editor platforms (Win64, optionally Linux).'
}
foreach($Key in @('PlatformAllowList','WhitelistPlatforms')){
 $Rule=$EditorModule.PSObject.Properties[$Key]
 if($Rule -and (@($Rule.Value | Sort-Object) -join ',') -cne (@($NativePlatforms | Sort-Object) -join ',')){
  throw 'The embedded Editor module must be restricted to the native platforms in its manifest.'
 }
}
if(!$EditorModule.PlatformAllowList -and !$EditorModule.WhitelistPlatforms){throw 'The embedded Editor module must explicitly allow its native platforms.'}
foreach($Platform in $NativePlatforms){if($Platform -in $EditorModule.PlatformDenyList -or $Platform -in $EditorModule.BlacklistPlatforms){throw "The embedded Editor module must be enabled on $Platform."}}
foreach($Key in @('TargetAllowList','WhitelistTargets')){
 if($EditorModule.$Key -and (@($EditorModule.$Key).Count -ne 1 -or $EditorModule.$Key[0] -cne 'Editor')){throw 'The embedded SDK must allow only Editor targets.'}
}
$NativeLibrary="Source/ThirdParty/$($Embedding.prefix)SDK/Win64/$($Embedding.prefix)Model.dll"
if($Embedding.nativeLibrary -cne $NativeLibrary -or
   (Get-FileHash -LiteralPath "$Plugin/$NativeLibrary").Hash -ne $Embedding.nativeSha256){
 throw 'The native DLL does not match the embedded SDK manifest. Update the embedding.'
}
$NativeLibraries=if($Embedding.nativeLibraries){@($Embedding.nativeLibraries)}else{@(@{platform='Win64';path=$NativeLibrary;sha256=$Embedding.nativeSha256})}
if((@($NativeLibraries.platform | Sort-Object) -join ',') -cne (@($NativePlatforms | Sort-Object) -join ',')){throw 'Native library inventory must match the Editor platform list.'}
foreach($Library in $NativeLibraries){
 $FileName=if($Library.platform -eq 'Win64'){"$($Embedding.prefix)Model.dll"}else{"lib$($Embedding.prefix)Model.so"}
 $ExpectedPath="Source/ThirdParty/$($Embedding.prefix)SDK/$($Library.platform)/$FileName"
 if($Library.path -cne $ExpectedPath -or !(Test-Path -LiteralPath "$Plugin/$ExpectedPath" -PathType Leaf) -or
    (Get-FileHash -LiteralPath "$Plugin/$ExpectedPath").Hash -ne $Library.sha256){throw "Native $($Library.platform) library does not match the embedding manifest."}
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
function Test-GameModule($Module,[string]$Platform,[string]$Configuration){
 if($Module.Type -notin @('Runtime','RuntimeNoCommandlet','RuntimeAndProgram','CookedOnly','ClientOnly','ClientOnlyNoCommandlet')){return $false}
 foreach($Scope in @(@('Platform',$Platform,'WhitelistPlatforms','BlacklistPlatforms'),@('Target','Game','WhitelistTargets','BlacklistTargets'),@('TargetConfiguration',$Configuration,'WhitelistTargetConfigurations','BlacklistTargetConfigurations'))){
  $Allow=$Module.PSObject.Properties[$Scope[0]+'AllowList'];if(!$Allow -or $null -eq $Allow.Value){$Allow=$Module.PSObject.Properties[$Scope[2]]}
  $Deny=$Module.PSObject.Properties[$Scope[0]+'DenyList'];if(!$Deny -or $null -eq $Deny.Value){$Deny=$Module.PSObject.Properties[$Scope[3]]}
  if($Allow -and $null -ne $Allow.Value -and ($Scope[0] -eq 'Platform' -or @($Allow.Value).Count) -and $Scope[1] -notin $Allow.Value){return $false}
  if($Deny -and $Scope[1] -in $Deny.Value){return $false}
 }
 return $true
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
 foreach($Library in $NativeLibraries){Normalize-SdkDocumentNames "$(Split-Path "$Staged/$($Library.path)" -Parent)/Documentation" '\.(html|css|js|json|md)$|^NOTICE\.txt$'}
 foreach($Entry in Get-ChildItem -LiteralPath $Staged -Recurse -Force){
  $Relative=$Entry.FullName.Substring($Staged.Length+1).Replace('\','/')
  if($Entry.PSIsContainer -and $Relative -ceq 'Content/Python/Lib/site-packages'){continue}
  $Stem=if($Entry.PSIsContainer){$Entry.Name}else{$Entry.BaseName -replace '\.(Build|Target)$',''}
  if($Stem -notmatch '^[A-Za-z0-9_]+$'){throw "Fab file naming requires English letters, digits and underscores: $Relative"}
 }
 $Log=Join-Path $Reports ('FabBuild-'+$Name+'-UE'+$EngineVersion+'.log')
 & $UAT BuildPlugin "-Plugin=$DescriptorPath" "-Package=$Built" -Rocket "-TargetPlatforms=$($TargetPlatforms -join '+')" -NoDeleteHostProject *> $Log
 if($LASTEXITCODE){throw "BuildPlugin failed. See $Log."}
 if(Select-String -LiteralPath $Log -Pattern 'Warning: Plugin .+ does not list plugin|\bwarning [A-Z]+\d+:' -Quiet){
  throw "BuildPlugin reported dependency or compiler warnings. See $Log."
 }
 # Inspect actual UBT products and receipts before removing UAT's temporary host.
 # A source/Fab ZIP contains the Editor DLL; game build products must never depend on it.
 $RuntimeBuilds=@()
 $SdkPattern='(?i)(?:^|[.-])'+[regex]::Escape($Embedding.module)+'(?:[.-]|$)|^(?:lib)?'+[regex]::Escape("$($Embedding.prefix)Model")+'\.(?:dll|so)$'
 foreach($Manifest in Get-ChildItem -LiteralPath "$Built/HostProject/Saved" -Filter 'Manifest-*.xml' -File -ErrorAction SilentlyContinue){
  if($Manifest.BaseName -notmatch '^Manifest-(?:UnrealGame|UE4Game)-(.+)-(Development|Shipping)$'){continue}
  $Platform=$Matches[1]; $Configuration=$Matches[2]
  [xml]$BuildManifest=Get-Content -LiteralPath $Manifest.FullName -Raw
  $Products=@($BuildManifest.BuildManifest.BuildProducts.string)
  if($Products | Where-Object {($_ -split '[\\/]')[-1] -match $SdkPattern}){throw "Editor SDK leaked into $Platform $Configuration game build products."}
  $RuntimeBuilds+=@{platform=$Platform;configuration=$Configuration;products=$Products.Count;editorSdkExcluded=$true}
 }
 foreach($Platform in $TargetPlatforms){
  foreach($Configuration in @('Development','Shipping')){
   $ExpectedModules=@($Descriptor.Modules | Where-Object {Test-GameModule $_ $Platform $Configuration})
   if($ExpectedModules.Count -and !@($RuntimeBuilds | Where-Object {$_.platform -eq $Platform -and $_.configuration -eq $Configuration}).Count){
    throw "BuildPlugin skipped the requested $Platform $Configuration Runtime build. Install the engine platform components/toolchain, or explicitly validate a supported subset."
   }
  }
 }
 foreach($Receipt in Get-ChildItem -LiteralPath "$Built/HostProject" -Filter '*.target' -File -Recurse){
  $TargetReceipt=Get-Content -LiteralPath $Receipt.FullName -Raw | ConvertFrom-Json
  if($TargetReceipt.TargetType -notin @('Game','Client','Server')){continue}
  $Dependencies=@($TargetReceipt.RuntimeDependencies | ForEach-Object Path)+@($TargetReceipt.BuildProducts | ForEach-Object Path)
  if($Dependencies | Where-Object {($_ -split '[\\/]')[-1] -match $SdkPattern}){throw 'An Unreal runtime receipt depends on the Editor SDK.'}
 }
 foreach($Library in $NativeLibraries){
  if(!(Test-Path -LiteralPath "$Built/$($Library.path)" -PathType Leaf) -or (Get-FileHash -LiteralPath "$Built/$($Library.path)").Hash -ne $Library.sha256){
   throw "BuildPlugin did not retain the embedded $($Library.platform) native library."
  }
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
  $DescriptorEntry=$Zip.Entries | Where-Object {$_.FullName.Replace('\','/') -ceq "$Name/$Name.uplugin"}
  $Reader=[IO.StreamReader]::new($DescriptorEntry.Open())
  try{$ArchiveDescriptor=$Reader.ReadToEnd() | ConvertFrom-Json}finally{$Reader.Dispose()}
  if(($ArchiveDescriptor.SupportedTargetPlatforms | ConvertTo-Json -Compress) -cne ($Descriptor.SupportedTargetPlatforms | ConvertTo-Json -Compress)){
   throw 'The archive changed the owning plugin supported platforms.'
  }
  if("$Name/$Name.uplugin" -cnotin $Entries -or "$Name/$NativeLibrary" -cnotin $Entries -or
     "$Name/LICENCES/CyUEMCPSDK_MIT.txt" -cnotin $Entries -or
     ($Entries | Where-Object {$_ -match '\.(exe|msi)$' -or !($_.StartsWith("$Name/"))})){
   throw 'Fab submission archive did not match the staged plugin.'
  }
  foreach($Library in $NativeLibraries){if("$Name/$($Library.path)" -cnotin $Entries){throw "Fab archive omitted the $($Library.platform) Editor library."}}
 }finally{$Zip.Dispose()}
 $Validation=Join-Path $Reports ('FabValidation-'+$Name+'-UE'+$EngineVersion+'-'+[guid]::NewGuid().ToString('N')+'.json')
 @{plugin=$Name;engine=$EngineVersion;engineBuild=$Version;targetPlatforms=$TargetPlatforms;declaredPlatforms=$Descriptor.SupportedTargetPlatforms;editorModule=$Embedding.module;nativeTarget='Editor';nativePlatforms=$NativePlatforms;runtimeBuilds=$RuntimeBuilds;archiveSha256=(Get-FileHash -LiteralPath $Archive).Hash.ToLowerInvariant();buildLog=$Log} | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $Validation -Encoding utf8
 if(!$ValidateOnly){
  New-Item -ItemType Directory -Path (Split-Path $Output -Parent) -Force | Out-Null
  Move-Item -LiteralPath $Archive -Destination $Output
  Write-Output $Output
 }
 Write-Output "Fab package checks passed for $Name on UE $EngineVersion ($($TargetPlatforms -join ', ')). Validation: $Validation"
}finally{
 $Resolved=(Resolve-Path -LiteralPath $Work).Path
 if((Split-Path $Resolved -Parent) -ne (Resolve-Path -LiteralPath $Reports).Path -or
    (Split-Path $Resolved -Leaf) -notmatch '^FabValidation-[a-f0-9]{32}$' -or
    (Get-Item -LiteralPath $Resolved -Force).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)){
  throw "Unsafe Fab validation cleanup path: $Resolved"
 }
 Remove-Item -LiteralPath $Resolved -Recurse -Force
}
