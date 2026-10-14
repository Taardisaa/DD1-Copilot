param([string]$BuildDirectory = '')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$source = Join-Path $projectRoot 'native\Blindest-Dungeon\Source'
$bin = Join-Path $projectRoot 'native\bin'
if (!$BuildDirectory) { $BuildDirectory = Join-Path $projectRoot 'build\native-mod' }
& (Join-Path $source 'Mod\build.ps1') -NoDeploy -BuildDirectory $BuildDirectory
if ($LASTEXITCODE -ne 0) { throw 'Mod build failed.' }
$version = (Get-Content -LiteralPath (Join-Path $projectRoot 'package.json') -Raw | ConvertFrom-Json).version
& (Join-Path $source 'launcher\build.ps1') -Version $version
if ($LASTEXITCODE -ne 0) { throw 'Launcher build failed.' }
New-Item -ItemType Directory -Path $bin -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $source 'Mod\build\ddaccess.dll') -Destination $bin -Force
$manifest = Get-Content -LiteralPath (Join-Path $source 'Mod\build\ddaccess.build.json') -Raw | ConvertFrom-Json
$manifest | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $bin 'ddaccess.build.json') -Encoding utf8
Copy-Item -LiteralPath (Join-Path $source 'launcher\build\DarkestAccess.exe') -Destination $bin -Force
Copy-Item -LiteralPath (Join-Path $source 'Mod\lib\prism\prism.dll') -Destination $bin -Force
& node (Join-Path $PSScriptRoot 'native-manifest.mjs') --write
if ($LASTEXITCODE -ne 0) { throw 'Native package verification failed.' }
Write-Host '[+] Native build/package verified. No game files were changed.'
