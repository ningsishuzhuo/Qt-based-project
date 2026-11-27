param(
    [string]$BuildDir = 'build',
    [string]$Config = 'Release',
    [string]$OutDir = 'dist/FinalProjectQt-windows-x64',
    [string]$WinDeployQt = 'windeployqt'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path (Join-Path $BuildDir $Config) 'final_project_qt.exe'
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Executable not found: $exe" }
# Reject an output directory that contains the repository or input executable.
$outPath = [IO.Path]::GetFullPath($OutDir).TrimEnd([IO.Path]::DirectorySeparatorChar)
$rootPath = [IO.Path]::GetFullPath($root)
$exePath = [IO.Path]::GetFullPath($exe)
$prefix = $outPath + [IO.Path]::DirectorySeparatorChar
if ($outPath -eq [IO.Path]::GetPathRoot($outPath).TrimEnd([IO.Path]::DirectorySeparatorChar) -or $rootPath -eq $outPath -or $rootPath.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase) -or $exePath.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) { throw 'Unsafe output directory' }
if (Test-Path -LiteralPath $OutDir) { Remove-Item -LiteralPath $OutDir -Recurse -Force }
New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
Copy-Item -LiteralPath $exe -Destination $OutDir
Copy-Item -LiteralPath (Join-Path $root 'assets') -Destination $OutDir -Recurse
$mode = if ($Config -ieq 'Debug') { '--debug' } else { '--release' }
& $WinDeployQt $mode --compiler-runtime --add-plugin-types multimedia (Join-Path $OutDir 'final_project_qt.exe')
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed: $LASTEXITCODE" }
$suffix = if ($Config -ieq 'Debug') { 'd' } else { '' }
$required = @('final_project_qt.exe', "Qt6Core$suffix.dll", "Qt6Gui$suffix.dll", "Qt6Widgets$suffix.dll", "Qt6Multimedia$suffix.dll", "platforms/qwindows$suffix.dll", "multimedia/ffmpegmediaplugin$suffix.dll", 'assets/Type.ttf', 'assets/music/大厅.mp3', 'assets/music/角色选择.mp3', 'assets/music/普通战.mp3', 'assets/music/boss战.mp3')
foreach ($file in $required) {
    if (!(Test-Path -LiteralPath (Join-Path $OutDir $file) -PathType Leaf)) { throw "Missing package file: $file" }
}
Write-Host "Package verified: $OutDir"
