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
Copy-Item -LiteralPath "$CyUIRoot/third_party/miniz/LICENSE" -Destination "$Notices/Miniz.txt" -Force
Copy-Item -LiteralPath "$SDKRoot/Documentation" -Destination "$Root/Plugins/CyUEMCPSDK/Resources/Native/Win64" -Recurse -Force
$SDKCommit=(& git -C $SDKRoot -c "safe.directory=$($SDKRoot.Replace('\','/'))" rev-parse HEAD)
if($LASTEXITCODE){throw 'Cannot identify upstream SDK revision'}
$UIHashes=[ordered]@{}
foreach($File in @('examples/chat_app/main.cpp','examples/chat_app/workspace_ui.hpp','examples/chat_app/attachments.hpp','examples/chat_app/clipboard.hpp','src/chat_panel.cpp','src/chat_controller.cpp')) {
 $UIHashes[$File]=(Get-FileHash -LiteralPath (Join-Path $SDKRoot $File) -Algorithm SHA256).Hash.ToLowerInvariant()
}
@{sdk_commit=$SDKCommit;ui_sources=$UIHashes;interface='upstream-chat-lab';host_addition='active-unreal-editor-capture'} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath "$Root/Plugins/CyUEMCPSDK/Resources/Native/Versions.json" -Encoding utf8
Write-Output 'Native CyMCPSDK/CyUI runtime and notices staged. No Python/CEF installation is required.'
