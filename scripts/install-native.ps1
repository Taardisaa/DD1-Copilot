param([string]$GameDirectory = $env:DD1_GAME_DIR, [switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'resolve_game_directory.ps1')
$GameDirectory = Resolve-Dd1GameDirectory -GameDirectory $GameDirectory
$projectRoot = Split-Path -Parent $PSScriptRoot
& node (Join-Path $PSScriptRoot 'native-manifest.mjs')
if ($LASTEXITCODE -ne 0) { throw 'Native package verification failed; installation cancelled.' }
if (!(Test-Path -LiteralPath (Join-Path $GameDirectory 'Darkest.exe'))) { throw 'Darkest.exe not found in the target game directory.' }
if ($CheckOnly) { Write-Host '[+] Native files and target checked; no game files were changed.'; return }
if (Get-Process -Name 'Darkest*' -ErrorAction SilentlyContinue) { throw 'Close Darkest Dungeon and its launcher before installation.' }
$backup = Join-Path $projectRoot ('backups\native-install-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $backup | Out-Null
$names = @('ddaccess.dll', 'DarkestAccess.exe', 'prism.dll', 'DD1-THIRD-PARTY-NOTICES.txt')
$existing = @{}
foreach ($name in $names) {
    $target = Join-Path $GameDirectory $name
    $existing[$name] = Test-Path -LiteralPath $target
    if ($existing[$name]) {
        Copy-Item -LiteralPath $target -Destination (Join-Path $backup $name)
        if ((Get-FileHash -LiteralPath $target).Hash -ne (Get-FileHash -LiteralPath (Join-Path $backup $name)).Hash) { throw 'Backup verification failed; no installation performed.' }
    }
}
# Do not overwrite files that another process/user changed during backup.
foreach ($name in $names) {
    $target = Join-Path $GameDirectory $name
    if ((Test-Path -LiteralPath $target) -ne $existing[$name] -or ($existing[$name] -and
        (Get-FileHash -LiteralPath $target).Hash -ne (Get-FileHash -LiteralPath (Join-Path $backup $name)).Hash)) { throw 'Target changed after backup; installation cancelled.' }
}
$written = @()
try {
    foreach ($name in $names) {
        $source = Join-Path $projectRoot ('native\bin\' + $name)
        $target = Join-Path $GameDirectory $name
        $written += $name
        Copy-Item -LiteralPath $source -Destination $target -Force
        if ((Get-FileHash -LiteralPath $source).Hash -ne (Get-FileHash -LiteralPath $target).Hash) { throw 'Installed file hash mismatch.' }
    }
} catch {
    foreach ($name in $written) {
        $target = [IO.Path]::GetFullPath((Join-Path $GameDirectory $name))
        if ([IO.Path]::GetDirectoryName($target) -ne [IO.Path]::GetFullPath($GameDirectory).TrimEnd('\')) { throw 'Rollback target escaped the game directory.' }
        if ($existing[$name]) { Copy-Item -LiteralPath (Join-Path $backup $name) -Destination $target -Force }
        else { Remove-Item -LiteralPath $target -Force -ErrorAction SilentlyContinue }
    }
    throw
}
[ordered]@{installed=$true; gameDirectory=$GameDirectory; backup=$backup; files=$names} | ConvertTo-Json
