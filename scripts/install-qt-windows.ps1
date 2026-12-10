param([string]$Destination = "$pwd/.tools/Qt")
$ErrorActionPreference = 'Stop'
# Downloads the official Qt binaries the app needs, straight from the Qt
# online repository (Qt 6.11 repositories are split by compiler).
$base = 'https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6112/qt6_6112_msvc2022_64'
[xml]$index = (Invoke-WebRequest "$base/Updates.xml").Content
# Package name -> which of its archives to install.
$wanted = [ordered]@{
  'qt.qt6.6112.win64_msvc2022_64'                      = '^(qtbase|qttools|qtsvg|qtdeclarative|d3dcompiler|opengl32sw)'
  'qt.qt6.6112.addons.qtshadertools.win64_msvc2022_64' = '^qtshadertools'
}
New-Item -ItemType Directory -Force $Destination | Out-Null
foreach ($name in $wanted.Keys) {
  $package = $index.Updates.PackageUpdate | Where-Object { $_.Name -eq $name }
  if (!$package) { throw "Official Qt package metadata was not found: $name" }
  foreach ($archive in ($package.DownloadableArchives -split ', ')) {
    if ($archive -notmatch $wanted[$name]) { continue }
    $url = "$base/$($package.Name)/$($package.Version)$archive"
    $file = Join-Path $Destination $archive
    Invoke-WebRequest $url -OutFile $file
    Invoke-WebRequest "$url.sha1" -OutFile "$file.sha1"
    $expected = (Get-Content "$file.sha1" -Raw).Trim().ToLower()
    $actual = (Get-FileHash $file -Algorithm SHA1).Hash.ToLower()
    if ($actual -ne $expected) { throw "Checksum mismatch: $archive" }
    & 7z x -y "-o$Destination" $file | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Extraction failed: $archive" }
    Remove-Item $file, "$file.sha1"
  }
}
# Qt 6.11 archives contain bin/lib/include directly at the archive root.
$prefix = $Destination
if (!(Test-Path "$prefix/bin/qmake.exe")) { throw 'Qt install layout does not match expected prefix' }
if (!(Test-Path "$prefix/bin/qsb.exe")) { throw 'Qt Shader Tools were not installed' }
"[Paths]`nPrefix=.." | Set-Content "$prefix/bin/qt.conf" -Encoding utf8
if ($env:GITHUB_ENV) { "QT_ROOT_DIR=$prefix" >> $env:GITHUB_ENV; "$prefix/bin" >> $env:GITHUB_PATH }
Write-Output "Qt prefix: $prefix"
