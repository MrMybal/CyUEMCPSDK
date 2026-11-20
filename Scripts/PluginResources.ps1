function Copy-PluginResources([string]$Source, [string]$Destination) {
    $SourceRoot = (Get-Item -LiteralPath $Source).FullName.TrimEnd('\','/')
    New-Item -ItemType Directory -Force -Path $Destination | Out-Null
    foreach ($File in Get-ChildItem -LiteralPath $SourceRoot -Recurse -File -Force) {
        $Relative = $File.FullName.Substring($SourceRoot.Length + 1)
        if ($File.Extension -in @('.exe', '.msi') -or $Relative -like 'Native\Win64\*') { continue }
        $Target = Join-Path $Destination $Relative
        New-Item -ItemType Directory -Force -Path (Split-Path $Target -Parent) | Out-Null
        Copy-Item -LiteralPath $File.FullName -Destination $Target -Force
    }
}
