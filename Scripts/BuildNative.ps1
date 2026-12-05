param(
 [string]$SDKRoot=(Join-Path $PSScriptRoot '../../CyMCPSDK'),
 [string]$CyUIRoot=(Join-Path $PSScriptRoot '../../CyImgui_Interface'),
 [string]$Configuration='Release', [string]$SDKRevision, [string]$CyUIRevision, [string]$CurlRoot,
 [switch]$SkipTests, [switch]$KeepBuildFiles,
 [bool]$CodeMode=$true, [switch]$Insight, [string]$QuickJSRoot, [string]$CyInsightSource,
 [ValidateRange(1,32)][int]$TestParallel=4
)
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
. "$PSScriptRoot/PluginResources.ps1"
$CMake=(Get-Command cmake -ErrorAction SilentlyContinue).Source
if (!$CMake) { $CMake='C:/Program Files/Microsoft Visual Studio/2022/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe' }
if (!(Test-Path -LiteralPath $CMake)) { throw 'Install CMake 3.24+ or the Visual Studio CMake component.' }
$SDKRoot=(Resolve-Path -LiteralPath $SDKRoot).Path
$CyUIRoot=(Resolve-Path -LiteralPath $CyUIRoot).Path
if($CurlRoot){$CurlRoot=(Resolve-Path -LiteralPath $CurlRoot).Path}
$NativeResources=Join-Path $Root 'Plugins/CyUEMCPSDK/Resources/Native'
$ThirdParty=Join-Path $Root 'Plugins/CyUEMCPSDK/Source/ThirdParty/CyMCPSDK/Win64'
$VersionFile=Join-Path $NativeResources 'Versions.json'
$IntegrationVersion=(Get-Content -LiteralPath "$Root/Plugins/CyUEMCPSDK/CyUEMCPSDK.uplugin" -Raw | ConvertFrom-Json).VersionName
$Pin=Get-Content -LiteralPath $VersionFile -Raw | ConvertFrom-Json
if(!$SDKRevision){$SDKRevision=$Pin.sdk_commit}
if(!$CyUIRevision){$CyUIRevision=$Pin.cyui_commit}
function Get-CleanHead([string]$SourcePath){
 $GitArgs=@('-C',$SourcePath,'-c',"safe.directory=$($SourcePath.Replace('\','/'))",'--no-optional-locks')
 $Commit=& git @GitArgs rev-parse HEAD
 if($LASTEXITCODE){throw "Cannot identify the revision at $SourcePath"}
 $Changes=& git @GitArgs status --porcelain
 if($LASTEXITCODE -or $Changes){throw "Build from clean upstream sources to identify the compiled revision: $SourcePath"}
 return $Commit
}
$SDKCommit=Get-CleanHead $SDKRoot
if($SDKRevision -notmatch '^[a-f0-9]{40}$' -or $SDKCommit -ne $SDKRevision){throw "CyMCPSDK checkout at $SDKCommit, expected full revision $SDKRevision."}
$CyUICommit=Get-CleanHead $CyUIRoot
if($CyUIRevision -notmatch '^[a-f0-9]{40}$' -or $CyUICommit -ne $CyUIRevision){throw "CyUI checkout at $CyUICommit, expected full revision $CyUIRevision."}
$SDKVersion=[regex]::Match((Get-Content -LiteralPath "$SDKRoot/CMakeLists.txt" -Raw),'project\(CyMCPSDK VERSION ([\d.]+)').Groups[1].Value
if(!$SDKVersion){throw 'Cannot identify upstream SDK version'}
$CyUIVersion=[regex]::Match((Get-Content -LiteralPath "$CyUIRoot/CMakeLists.txt" -Raw),'project\(CyUI VERSION ([\d.]+)').Groups[1].Value
if(!$CyUIVersion){throw 'Cannot identify upstream CyUI version'}
$Build=Join-Path $Root 'Builds/Native'
try {
$Testing=if($SkipTests){'OFF'}else{'ON'}
$Configure=@('-S',"$Root/Native",'-B',$Build,'-G','Visual Studio 17 2022','-A','x64',"-DCYMCP_SOURCE_DIR=$SDKRoot","-DCYMCP_CYUI_SOURCE_DIR=$CyUIRoot","-DBUILD_TESTING=$Testing")
$Configure+="-DCYMCP_BUILD_CODE_MODE=$(if($CodeMode){'ON'}else{'OFF'})"
$Configure+="-DCYMCP_ENABLE_INSIGHT=$(if($Insight){'ON'}else{'OFF'})"
if($QuickJSRoot){$Configure+="-DCYMCP_QUICKJS_SOURCE_DIR=$((Resolve-Path -LiteralPath $QuickJSRoot).Path)"}
if($CyInsightSource){$Configure+="-DFETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB=$((Resolve-Path -LiteralPath $CyInsightSource).Path)"}
if($CurlRoot){$Configure+="-DCURL_ROOT=$CurlRoot"}
& $CMake @Configure
if($LASTEXITCODE){throw 'Native configure failed'}
& $CMake --build $Build --config $Configuration --parallel 4
if($LASTEXITCODE){throw 'Native compilation failed'}
$Curl=Get-Content -LiteralPath "$Build/curl-$Configuration.json" -Raw | ConvertFrom-Json
$CurlHash=(Get-FileHash -LiteralPath $Curl.library -Algorithm SHA256).Hash.ToLowerInvariant()
if (!$SkipTests) {
 & (Join-Path (Split-Path $CMake) 'ctest.exe') --test-dir $Build -C $Configuration --parallel $TestParallel --output-on-failure
 if($LASTEXITCODE){throw 'Native tests failed'}
}
if((Get-CleanHead $SDKRoot) -ne $SDKCommit -or (Get-CleanHead $CyUIRoot) -ne $CyUICommit){
 throw 'An upstream source revision changed during compilation.'
}
& $CMake --install $Build --config $Configuration --prefix "$Root/Plugins/CyUEMCPSDK" --component Native
if($LASTEXITCODE){throw 'Native staging failed'}
if(!$Insight -and (Test-Path -LiteralPath "$ThirdParty/CyInsightLib.dll")){
 Remove-Item -LiteralPath "$ThirdParty/CyInsightLib.dll" -Force
}
$Catalogue=Join-Path $Root 'Plugins/CyUEMCPSDK/Resources/Connectors/providers.json'
& "$Build/$Configuration/CyUECatalog.exe" $Catalogue
if($LASTEXITCODE){throw 'Provider catalogue generation failed'}
$Notices=Join-Path $Root 'Plugins/CyUEMCPSDK/LICENCES'
Copy-Item -LiteralPath "$SDKRoot/LICENSE" -Destination "$Notices/CyMCPSDK-MIT.txt" -Force
Copy-Item -LiteralPath "$SDKRoot/THIRD_PARTY_NOTICES.md" -Destination "$Notices/CyMCPSDK-ThirdParty.txt" -Force
Copy-Item -LiteralPath "$SDKRoot/third_party/curl/COPYING" -Destination "$Notices/curl-COPYING.txt" -Force
foreach($Entry in @(@('LICENSE','CyUI-MIT.txt'),@('third_party/imgui/LICENSE.txt','DearImGui-MIT.txt'),@('third_party/md4c/LICENSE.md','MD4C-MIT.txt'),@('third_party/jetbrains-mono/OFL.txt','JetBrainsMono-OFL.txt'),@('third_party/lexilla/License.txt','Lexilla.txt'),@('third_party/scintilla/License.txt','Scintilla.txt'),@('third_party/SciTE-Properties-License.txt','SciTE-Properties.txt'))) {
 Copy-Item -LiteralPath (Join-Path $CyUIRoot $Entry[0]) -Destination (Join-Path $Notices $Entry[1]) -Force
}
foreach($Entry in @(@('nlohmann/LICENSE.MIT','nlohmann-json-MIT.txt'),@('httplib/LICENSE','cpp-httplib-MIT.txt'),@('picosha2/LICENSE','PicoSHA2-MIT.txt'))) {
 Copy-Item -LiteralPath (Join-Path "$SDKRoot/third_party" $Entry[0]) -Destination (Join-Path $Notices $Entry[1]) -Force
}
Copy-Item -LiteralPath "$CyUIRoot/third_party/miniz/LICENSE" -Destination "$Notices/Miniz.txt" -Force
Copy-PluginResources "$Root/Documentation" "$ThirdParty/Documentation"
$UIHashes=[ordered]@{}
foreach($File in @('examples/chat_app/main.cpp','examples/chat_app/application.hpp','examples/chat_app/workspace_ui.hpp','examples/chat_app/attachments.hpp','examples/chat_app/clipboard.hpp','src/chat_panel.cpp','src/chat_controller.cpp')) {
 $UIHashes[$File]=(Get-FileHash -LiteralPath (Join-Path $SDKRoot $File) -Algorithm SHA256).Hash.ToLowerInvariant()
}
[ordered]@{ui_sources=$UIHashes;integration_version=$IntegrationVersion;sdk_commit=$SDKCommit;sdk_version=$SDKVersion;cyui_commit=$CyUICommit;cyui_version=$CyUIVersion;code_mode_compiled=$CodeMode;quickjs_revision=$(if($CodeMode){'d7215b0ad3fc2c562e8317fd9bca058fd4863804'}else{$null});insight_enabled=[bool]$Insight;insight_revision=$(if($Insight){'bc844721f2c1be0d037cc506be4f7d0d921329a4'}else{$null});http_transport='libcurl-static';curl_version=$Curl.version;curl_library_sha256=$CurlHash;host_addition='active-unreal-editor-capture';interface='upstream-chat-lab'} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $VersionFile -Encoding utf8
New-Item -ItemType Directory -Path "$Root/Reports/Tools" -Force | Out-Null
foreach($Tool in @('CyUEEditorCheck.exe','CyUEMCPRelay.exe')){
 if(Test-Path -LiteralPath "$Build/$Configuration/$Tool"){
  Copy-Item -LiteralPath "$Build/$Configuration/$Tool" -Destination "$Root/Reports/Tools/$Tool" -Force
 }
}
# Developer tools link the same optional shared tracing runtime as the application.
$ToolInsight=Join-Path $Root 'Reports/Tools/CyInsightLib.dll'
if($Insight){Copy-Item -LiteralPath "$ThirdParty/CyInsightLib.dll" -Destination $ToolInsight -Force}
elseif(Test-Path -LiteralPath $ToolInsight){Remove-Item -LiteralPath $ToolInsight -Force}
$LegacyRelay=Join-Path $NativeResources 'Win64/CyUEMCPRelay.exe'
if(Test-Path -LiteralPath $LegacyRelay -PathType Leaf){Remove-Item -LiteralPath $LegacyRelay -Force}
Write-Output 'Native runtime and notices staged. Developer executables are under Reports/Tools.'
} finally {
 if(!$KeepBuildFiles -and (Test-Path -LiteralPath $Build)){
  $Resolved=(Resolve-Path -LiteralPath $Build).Path
  $Expected=[IO.Path]::GetFullPath((Join-Path $Root 'Builds/Native'))
  if($Resolved -ne $Expected -or (Get-Item -LiteralPath $Resolved -Force).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)){throw "Unsafe native build cleanup target: $Resolved"}
  Remove-Item -LiteralPath $Resolved -Recurse -Force
 }
}
