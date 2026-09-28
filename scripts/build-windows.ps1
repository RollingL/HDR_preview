param(
  [Parameter(Mandatory=$true)][string]$QtPrefix,
  [Parameter(Mandatory=$true)][string]$VcpkgRoot,
  [string]$BuildDirectory = 'build-windows'
)
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$env:PATH = "$QtPrefix/bin;$env:PATH"
cmake -S . -B $BuildDirectory -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$QtPrefix" "-DCMAKE_TOOLCHAIN_FILE=$VcpkgRoot/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
cmake --build $BuildDirectory --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
$env:PATH = "$(Resolve-Path "$BuildDirectory/vcpkg_installed/x64-windows/bin");$env:PATH"
$env:QT_QPA_PLATFORM = 'offscreen'
ctest --test-dir $BuildDirectory --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
