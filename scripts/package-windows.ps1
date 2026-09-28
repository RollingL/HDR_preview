param(
  [Parameter(Mandatory=$true)][string]$QtPrefix,
  [string]$BuildDirectory = 'build-windows'
)
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$stage = Join-Path $BuildDirectory 'portable'
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item "$BuildDirectory/HDRShelf.exe" $stage -Force
Copy-Item "$BuildDirectory/vcpkg_installed/x64-windows/bin/*.dll" $stage -Force
& "$QtPrefix/bin/windeployqt.exe" --release --compiler-runtime --no-translations --dir $stage "$stage/HDRShelf.exe"
if ($LASTEXITCODE -ne 0) { throw 'Qt deployment failed' }
Copy-Item README.md $stage -Force
Copy-Item docs/THIRD_PARTY.md $stage -Force
$licenses = Join-Path $stage 'licenses'
New-Item -ItemType Directory -Force $licenses | Out-Null
Get-ChildItem "$BuildDirectory/vcpkg_installed/x64-windows/share" -Recurse -Filter copyright | ForEach-Object {
  Copy-Item $_.FullName (Join-Path $licenses ($_.Directory.Name + '-copyright.txt')) -Force
}
# Keep Qt license texts with the dynamically linked, unmodified official libraries.
foreach ($name in @('LGPL-3.0-only.txt','GPL-3.0-only.txt','Qt-GPL-exception-1.0.txt')) {
  Invoke-WebRequest "https://raw.githubusercontent.com/qt/qtbase/v6.11.2/LICENSES/$name" -OutFile (Join-Path $licenses $name)
}
Copy-Item vcpkg.json $stage -Force
$env:QT_QPA_PLATFORM = 'offscreen'
$p = Start-Process -FilePath "$stage/HDRShelf.exe" -ArgumentList '--smoke-test' -Wait -PassThru
if ($p.ExitCode -ne 0) { throw 'Portable smoke test failed' }
Compress-Archive -Path "$stage/*" -DestinationPath "$BuildDirectory/HDRShelf-windows-x64.zip" -Force
