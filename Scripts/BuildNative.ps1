param(
 [string]$SDKRoot=(Join-Path $PSScriptRoot '../../CyMCPSDK'),
 [string]$CyUIRoot=(Join-Path $PSScriptRoot '../../CyImgui_Interface'),
 [string]$Configuration='Release', [switch]$SkipTests
)
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
$CMake=(Get-Command cmake -ErrorAction SilentlyContinue).Source
if (!$CMake) { $CMake='C:/Program Files/Microsoft Visual Studio/2022/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe' }
if (!(Test-Path -LiteralPath $CMake)) { throw 'Install CMake 3.24+ or the Visual Studio CMake component.' }
$SDKRoot=(Resolve-Path -LiteralPath $SDKRoot).Path
$CyUIRoot=(Resolve-Path -LiteralPath $CyUIRoot).Path
$Build=Join-Path $Root 'Builds/Native'
$Testing=if($SkipTests){'OFF'}else{'ON'}
& $CMake -S "$Root/Native" -B $Build -G 'Visual Studio 17 2022' -A x64 "-DCYMCP_SOURCE_DIR=$SDKRoot" "-DCYMCP_CYUI_SOURCE_DIR=$CyUIRoot" "-DBUILD_TESTING=$Testing"
if($LASTEXITCODE){throw 'Native configure failed'}
& $CMake --build $Build --config $Configuration --parallel 4
if($LASTEXITCODE){throw 'Native compilation failed'}
if (!$SkipTests) {
 & (Join-Path (Split-Path $CMake) 'ctest.exe') --test-dir $Build -C $Configuration --output-on-failure
 if($LASTEXITCODE){throw 'Native tests failed'}
}
& $CMake --install $Build --config $Configuration --prefix "$Root/Plugins/CyUEMCPSDK" --component Native
if($LASTEXITCODE){throw 'Native staging failed'}
$Catalogue=Join-Path $Root 'Plugins/CyUEMCPSDK/Resources/Connectors/providers.json'
& "$Build/$Configuration/CyUECatalog.exe" $Catalogue
if($LASTEXITCODE){throw 'Provider catalogue generation failed'}
$Notices=Join-Path $Root 'Plugins/CyUEMCPSDK/LICENCES'
Copy-Item -LiteralPath "$SDKRoot/LICENSE" -Destination "$Notices/CyMCPSDK-MIT.txt" -Force
Copy-Item -LiteralPath "$SDKRoot/THIRD_PARTY_NOTICES.md" -Destination "$Notices/CyMCPSDK-ThirdParty.txt" -Force
foreach($Entry in @(@('LICENSE','CyUI-MIT.txt'),@('third_party/imgui/LICENSE.txt','DearImGui-MIT.txt'),@('third_party/md4c/LICENSE.md','MD4C-MIT.txt'),@('third_party/jetbrains-mono/OFL.txt','JetBrainsMono-OFL.txt'),@('third_party/lexilla/License.txt','Lexilla.txt'),@('third_party/scintilla/License.txt','Scintilla.txt'),@('third_party/SciTE-Properties-License.txt','SciTE-Properties.txt'))) {
 Copy-Item -LiteralPath (Join-Path $CyUIRoot $Entry[0]) -Destination (Join-Path $Notices $Entry[1]) -Force
}
foreach($Entry in @(@('nlohmann/LICENSE.MIT','nlohmann-json-MIT.txt'),@('httplib/LICENSE','cpp-httplib-MIT.txt'),@('picosha2/LICENSE','PicoSHA2-MIT.txt'))) {
 Copy-Item -LiteralPath (Join-Path "$SDKRoot/third_party" $Entry[0]) -Destination (Join-Path $Notices $Entry[1]) -Force
}
$Assimp=Join-Path $Build '_deps/cyue_assimp-src'
foreach($Entry in @(@('LICENSE','Assimp-BSD.txt'),@('contrib/clipper/License.txt','Assimp-Clipper.txt'),@('contrib/earcut-hpp/LICENSE','Assimp-Earcut.txt'),@('contrib/openddlparser/LICENSE','Assimp-OpenDDL.txt'),@('contrib/poly2tri/LICENSE','Assimp-Poly2Tri.txt'),@('contrib/pugixml/LICENSE.md','Assimp-PugiXML.txt'),@('contrib/rapidjson/license.txt','Assimp-RapidJSON.txt'),@('contrib/zlib/LICENSE','Assimp-Zlib.txt'))) {
 Copy-Item -LiteralPath (Join-Path $Assimp $Entry[0]) -Destination (Join-Path $Notices $Entry[1]) -Force
}
# These upstream components carry their full license in a source header.
foreach($Entry in @(@('contrib/Open3DGC/o3dgcCommon.h','Assimp-Open3DGC.txt'),@('contrib/unzip/unzip.h','Assimp-Minzip.txt'),@('contrib/utf8cpp/source/utf8.h','Assimp-UTF8.txt'))) {
 $Header=Get-Content -LiteralPath (Join-Path $Assimp $Entry[0]) -Raw
 $End=$Header.IndexOf('*/'); if($End -lt 0){throw "Missing upstream license in $($Entry[0])"}
 $Header.Substring(0,$End+2) | Set-Content -LiteralPath (Join-Path $Notices $Entry[1]) -Encoding utf8
}
$Header=Get-Content -LiteralPath "$Assimp/contrib/Open3DGC/o3dgcArithmeticCodec.h" -Raw
$Header.Substring(0,$Header.IndexOf('#ifndef')) | Set-Content -LiteralPath "$Notices/Assimp-ArithmeticCodec.txt" -Encoding utf8
$Header=Get-Content -LiteralPath "$Assimp/contrib/stb/stb_image.h" -Raw
$Header.Substring($Header.LastIndexOf('/*')) | Set-Content -LiteralPath "$Notices/Assimp-STB.txt" -Encoding utf8
Write-Output 'Native CyMCPSDK/CyUI runtime and notices staged. No Python/CEF installation is required.'
