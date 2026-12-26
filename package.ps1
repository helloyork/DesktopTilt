# Makes dist\: the installer under the name people download, its checksum and the release notes.
# Nothing is uploaded. Afterwards test that very file (test\setup.ps1) and do not build again.
$ErrorActionPreference = 'Stop'; Set-Location $PSScriptRoot
$h = Get-Content src\version.h -Raw; $n = foreach ($p in 'MAJOR', 'MINOR', 'PATCH') { [regex]::Match($h, "DT_VERSION_$p (\d+)").Groups[1].Value }; $version = ($n -join '.') + '-stability.2'
if ((Test-Path .git) -and (git status --porcelain)) { throw 'There are changes that are not committed.' }
if (!((Get-Content CHANGELOG.md -Encoding UTF8) -match "^## $([regex]::Escape($version)) - \d{4}-\d\d-\d\d$")) { throw "CHANGELOG.md has no section for $version." }
$notes = "docs\release-notes\$version.md"; if (!(Test-Path $notes)) { throw "$notes is missing." }
& powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1; if ($LASTEXITCODE) { throw 'The build failed.' }
$t = "$env:TEMP\desktoptilt-check.txt"; $p = Start-Process bin\DesktopTiltSettings.exe "--check $t" -PassThru -Wait; Get-Content $t -Encoding UTF8; Remove-Item $t; if ($p.ExitCode) { throw 'The self-check failed.' }
$null = New-Item -ItemType Directory dist -Force; Get-ChildItem dist | Remove-Item
$exe = "dist\DesktopTilt-Setup-$version-x64.exe"; Copy-Item bin\DesktopTiltSetup.exe $exe; Copy-Item $notes dist\release-notes.md
$shown = (Get-Item $exe).VersionInfo.ProductVersion; if ($shown -ne $version) { throw "The installer says $shown, not $version." }
[IO.File]::WriteAllText("$PSScriptRoot\dist\SHA256SUMS.txt", "$((Get-FileHash $exe).Hash.ToLower())  $(Split-Path $exe -Leaf)`n")
Get-ChildItem dist | Format-Table Name, Length -HideTableHeaders; Get-Content dist\SHA256SUMS.txt; if (Test-Path .git) { "commit $(git rev-parse --short HEAD)" }
