$ErrorActionPreference = 'Stop'
$Workspace = $PSScriptRoot
$Root = Split-Path $Workspace -Parent
$Config = Get-Content -LiteralPath "$Workspace/cydoc.config.json" -Raw | ConvertFrom-Json
$Source = (Resolve-Path -LiteralPath "$Root/Documentation").Path
$Output = Join-Path $Workspace "internal/CyUEMCPSDK-Documentation-$($Config.version)-CyDoc-0.2.0.zip"
New-Item -ItemType Directory -Force -Path (Split-Path $Output -Parent) | Out-Null
Compress-Archive -LiteralPath $Source -DestinationPath $Output -CompressionLevel Optimal -Force
$Expected = @{}
foreach ($File in Get-ChildItem -LiteralPath $Source -Recurse -File) {
    $Relative = 'Documentation/' + $File.FullName.Substring($Source.Length + 1).Replace('\', '/')
    $Expected[$Relative] = (Get-FileHash -LiteralPath $File.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
}
$Archive = [IO.Compression.ZipFile]::OpenRead($Output)
try {
    $Payload = @($Archive.Entries | Where-Object { !$_.FullName.EndsWith('/') })
    if ($Payload.Count -ne $Expected.Count) { throw 'Offline archive file count differs from the export.' }
    foreach ($Entry in $Payload) {
        if (!$Expected.ContainsKey($Entry.FullName)) { throw "Unexpected archive entry: $($Entry.FullName)" }
        $Stream = $Entry.Open()
        $Hasher = [Security.Cryptography.SHA256]::Create()
        try { $Hash = [BitConverter]::ToString($Hasher.ComputeHash($Stream)).Replace('-', '').ToLowerInvariant() }
        finally { $Stream.Dispose(); $Hasher.Dispose() }
        if ($Hash -ne $Expected[$Entry.FullName]) { throw "Archive hash mismatch: $($Entry.FullName)" }
    }
} finally { $Archive.Dispose() }
[ordered]@{archive=$Output;files=$Expected.Count;sha256=(Get-FileHash -LiteralPath $Output -Algorithm SHA256).Hash.ToLowerInvariant();verified=$true} |
    ConvertTo-Json | Set-Content -LiteralPath "$Workspace/internal/package-report.json" -Encoding utf8
Write-Output "Verified $($Expected.Count) ZIP entries: $Output"
