param([Parameter(Mandatory)][string]$EditorConnection,[Parameter(Mandatory)][string]$Output,[string]$PluginRoot)
$ErrorActionPreference='Stop'
if(!$PluginRoot){$PluginRoot=Join-Path (Split-Path $PSScriptRoot -Parent) 'Plugins/CyUEMCPSDK'}
$Connection=(Get-Item -LiteralPath $EditorConnection).FullName
$Relay=Join-Path $PluginRoot 'Resources/Native/Win64/CyUEMCPRelay.exe'
if(!(Test-Path -LiteralPath $Relay)){throw 'Native MCP relay is missing. Build/package Resources/Native first.'}
@{mcpServers=@{CyUEMCP=@{command=[IO.Path]::GetFullPath($Relay);args=@('--editor',$Connection)}}} | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $Output -Encoding utf8
Write-Output "Configuration written: $Output (contains no token)"
