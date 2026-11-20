param(
 [Parameter(Mandatory)][string]$EditorConnection,
 [Parameter(Mandatory)][string]$Output,
 [string]$PluginRoot,
 [ValidateSet('Http','Stdio')][string]$Transport,
 [string]$RelayPath,
 [ValidatePattern('^[A-Za-z_][A-Za-z0-9_]*$')][string]$TokenVariable
)
$ErrorActionPreference='Stop'
$Connection=(Get-Item -LiteralPath $EditorConnection).FullName
$Destination=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if($Destination -eq $Connection){throw 'Choose an output separate from the private editor connection file.'}
$ServerName='CyUEMCP'
$Embedding=Join-Path $PSScriptRoot 'Embedding.json'
if(Test-Path -LiteralPath $Embedding){
 $ServerName=(Get-Content -LiteralPath $Embedding -Raw | ConvertFrom-Json).module
 if($ServerName -notmatch '^[A-Za-z][A-Za-z0-9_]+$'){throw 'The embedded module name is invalid.'}
}
if(!$Transport){$Transport=if($RelayPath){'Stdio'}else{'Http'}}
$RequiresToken=$false
if($Transport -eq 'Stdio'){
 if(!$RelayPath){
  $RelayPath=if($PluginRoot){Join-Path $PluginRoot 'Resources/Native/Win64/CyUEMCPRelay.exe'}else{
   Join-Path (Split-Path $PSScriptRoot -Parent) 'Reports/Tools/CyUEMCPRelay.exe'
  }
 }
 if(!(Test-Path -LiteralPath $RelayPath -PathType Leaf)){throw 'Provide the separately built developer relay with -RelayPath.'}
 $Server=@{command=(Get-Item -LiteralPath $RelayPath).FullName;args=@('--editor',$Connection)}
}else{
 $Info=Get-Content -LiteralPath $Connection -Raw | ConvertFrom-Json
 $Endpoint=[uri]$Info.url
 if(!$Endpoint.IsAbsoluteUri -or $Endpoint.Scheme -ne 'http' -or $Endpoint.Host -ne '127.0.0.1' -or
    $Endpoint.AbsolutePath -cne '/mcp' -or $Endpoint.Query -or $Endpoint.Fragment -or $Endpoint.UserInfo){
  throw 'Expected a native Unreal loopback MCP endpoint.'
 }
 $Server=@{type='http';url=$Endpoint.AbsoluteUri}
 $RequiresToken=if($Info.PSObject.Properties['require_token']){$Info.require_token}else{![string]::IsNullOrEmpty($Info.token)}
 if($RequiresToken){
  if([string]::IsNullOrEmpty($Info.token)){throw 'The selected MCP profile requires a token but the connection file has none.'}
  if(!$TokenVariable){$TokenVariable=$ServerName.ToUpperInvariant()+'_MCP_TOKEN'}
  $Server.headers=@{Authorization=('Bearer ${'+$TokenVariable+'}')}
 }
}
$Servers=@{}
$Servers[$ServerName]=$Server
@{mcpServers=$Servers} | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $Destination -Encoding utf8
if($RequiresToken){Write-Output "Set $TokenVariable from the selected editor connection file in your MCP client environment."}
Write-Output "Configuration written: $Destination (contains no token)"
