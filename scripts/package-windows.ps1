param(
  [Parameter(Mandatory=$true)][string]$QtPrefix,
  [string]$BuildDirectory = 'build-windows'
)
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$stage = Join-Path $BuildDirectory 'portable'
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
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
# Verify deployment without borrowing DLLs or plugins from the development environment.
$savedPath = $env:PATH
$savedPluginPath = $env:QT_PLUGIN_PATH
$savedPlatformPluginPath = $env:QT_QPA_PLATFORM_PLUGIN_PATH
$savedPlatform = $env:QT_QPA_PLATFORM
try {
  $env:PATH = "$env:SystemRoot/System32;$env:SystemRoot"
  $env:QT_PLUGIN_PATH = $null
  $env:QT_QPA_PLATFORM_PLUGIN_PATH = $null
  $env:QT_QPA_PLATFORM = 'offscreen'
  $stagePath = (Resolve-Path $stage).Path
  $p = Start-Process -FilePath "$stagePath/HDRShelf.exe" -WorkingDirectory $stagePath -ArgumentList '--smoke-test' -PassThru
  if (!$p.WaitForExit(60000)) {
    $p.Kill($true)
    throw 'Portable smoke test timed out after 60 seconds'
  }
  if ($p.ExitCode -ne 0) { throw "Portable smoke test failed: $($p.ExitCode)" }
} finally {
  $env:PATH = $savedPath
  $env:QT_PLUGIN_PATH = $savedPluginPath
  $env:QT_QPA_PLATFORM_PLUGIN_PATH = $savedPlatformPluginPath
  $env:QT_QPA_PLATFORM = $savedPlatform
}
Compress-Archive -Path "$stage/*" -DestinationPath "$BuildDirectory/HDRShelf-windows-x64.zip" -Force
