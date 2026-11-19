param([string]$ProjectPath=(Join-Path $PSScriptRoot '../Builds/UE5.3/CyUEHost.uproject'))
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
$Boundary=[IO.Path]::GetFullPath((Join-Path $Root 'Builds')).TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
$Project=(Resolve-Path -LiteralPath $ProjectPath).Path
if(!$Project.StartsWith($Boundary,[StringComparison]::OrdinalIgnoreCase) -or [IO.Path]::GetFileName($Project) -ne 'CyUEHost.uproject'){throw 'Cleanup is restricted to the generated CyUEHost validation project inside this repository Builds directory.'}
$Directory=Split-Path $Project -Parent
$Targets=@((Join-Path $Directory 'Intermediate'))
if(Test-Path -LiteralPath "$Directory/Plugins"){
 foreach($Plugin in Get-ChildItem -LiteralPath "$Directory/Plugins" -Directory){$Targets+=Join-Path $Plugin.FullName 'Intermediate'}
}
foreach($Target in $Targets){
 if(!(Test-Path -LiteralPath $Target)){continue}
 $Resolved=(Resolve-Path -LiteralPath $Target).Path
 if(!$Resolved.StartsWith($Directory.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase) -or (Get-Item -LiteralPath $Resolved -Force).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)){throw "Unsafe compilation cleanup target: $Resolved"}
 Remove-Item -LiteralPath $Resolved -Recurse -Force
}
Write-Output "Compilation intermediates removed; project, binaries, Content, Saved and Config preserved: $Project"
