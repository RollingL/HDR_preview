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
& "$QtPrefix/bin/windeployqt.exe" --release --no-compiler-runtime --no-translations --dir $stage "$stage/HDRShelf.exe"
if ($LASTEXITCODE -ne 0) { throw 'Qt deployment failed' }
# windeployqt selects qwindows only; packaged automated checks also need offscreen.
Copy-Item "$QtPrefix/plugins/platforms/qoffscreen.dll" (Join-Path $stage 'platforms') -Force
# Use the official redistributable DLL directory, never runtime DLLs from System32.
# App-local CRT deployment keeps this ZIP usable without an administrator installer.
$crt = Join-Path $env:VCToolsRedistDir 'x64/Microsoft.VC143.CRT'
if (!(Test-Path "$crt/vcruntime140.dll") -or !(Test-Path "$crt/msvcp140.dll")) {
  throw "MSVC x64 redistributable DLL directory is missing: $crt"
}
Copy-Item "$crt/*.dll" $stage -Force
Copy-Item docs/USER_GUIDE.md (Join-Path $stage 'README.md') -Force
foreach ($document in @('CHANGELOG.md','REGRESSION_CHECKLIST.md','RECOVERY.md','THIRD_PARTY.md')) {
  Copy-Item (Join-Path 'docs' $document) $stage -Force
}
$revision = git rev-parse HEAD
if ($LASTEXITCODE -ne 0) { throw 'Cannot identify packaged Git revision' }
$versionEntry = Select-String -LiteralPath "$BuildDirectory/CMakeCache.txt" -Pattern '^CMAKE_PROJECT_VERSION:STATIC=(\d+\.\d+\.\d+)$'
if (!$versionEntry) { throw 'Cannot identify packaged application version' }
$version = $versionEntry.Matches[0].Groups[1].Value
$qtVersion = & "$QtPrefix/bin/qmake.exe" -query QT_VERSION
if ($LASTEXITCODE -ne 0) { throw 'Cannot identify packaged Qt version' }
$manifest = Get-Content vcpkg.json -Raw | ConvertFrom-Json
@"
HDRShelf Windows x64 $version portable build
Git revision: $revision
Qt version: $qtVersion
vcpkg baseline: $($manifest.'builtin-baseline')
Build time (UTC): $([DateTime]::UtcNow.ToString('o'))
"@ | Set-Content (Join-Path $stage 'BUILD_INFO.txt') -Encoding utf8
$licenses = Join-Path $stage 'licenses'
New-Item -ItemType Directory -Force $licenses | Out-Null
Copy-Item assets/icons/LICENSE (Join-Path $licenses 'Lucide-ISC.txt') -Force
@'
Microsoft Visual C++ Runtime
The app-local release runtime DLLs are copied from the Visual Studio
VCToolsRedistDir/x64/Microsoft.VC143.CRT redistributable directory.
They remain Microsoft components and are distributed only with this application.
Deployment documentation: https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files
App-local runtime servicing requires an updated application package.
'@ | Set-Content (Join-Path $licenses 'Microsoft-Visual-Cpp-Runtime.txt') -Encoding utf8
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
  foreach ($test in @('--smoke-test', '--self-test')) {
    $p = Start-Process -FilePath "$stagePath/HDRShelf.exe" -WorkingDirectory $stagePath -ArgumentList $test -PassThru
    if (!$p.WaitForExit(60000)) {
      $p.Kill($true)
      throw "Portable $test timed out after 60 seconds"
    }
    if ($p.ExitCode -ne 0) { throw "Portable $test failed: $($p.ExitCode)" }
  }
} finally {
  $env:PATH = $savedPath
  $env:QT_PLUGIN_PATH = $savedPluginPath
  $env:QT_QPA_PLATFORM_PLUGIN_PATH = $savedPlatformPluginPath
  $env:QT_QPA_PLATFORM = $savedPlatform
}
Compress-Archive -Path "$stage/*" -DestinationPath "$BuildDirectory/HDRShelf-$version-windows-x64.zip" -Force
