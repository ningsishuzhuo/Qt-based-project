param([string]$PackageDir)

$ErrorActionPreference = 'Stop'
if (!$env:QT_ROOT_DIR) { throw 'QT_ROOT_DIR must identify the installed Qt kit' }
$qtRoot = [IO.Path]::GetFullPath($env:QT_ROOT_DIR).TrimEnd('\')
$env:PATH = ($env:PATH -split ';' | Where-Object {
    if ($_.Trim()) {
        $entry = [IO.Path]::GetFullPath([Environment]::ExpandEnvironmentVariables($_.Trim().Trim('"'))).TrimEnd('\')
        $entry -ne $qtRoot -and !$entry.StartsWith("$qtRoot\", [StringComparison]::OrdinalIgnoreCase)
    }
}) -join ';'
Get-ChildItem Env: | Where-Object { $_.Name -like 'QT_*' -or $_.Name -like 'QML*IMPORT_PATH' } |
    ForEach-Object { Remove-Item -LiteralPath "Env:$($_.Name)" }
Write-Host 'Removed the Qt SDK directories from PATH and cleared Qt and QML environment overrides.'

if ($PackageDir) {
    $package = (Resolve-Path -LiteralPath $PackageDir).Path
    $dlls = @('Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll', 'Qt6Multimedia.dll',
        'platforms/qwindows.dll', 'multimedia/ffmpegmediaplugin.dll')
    $files = @('final_project_qt.exe', 'assets/Type.ttf', 'assets/music/大厅.mp3',
        'assets/music/角色选择.mp3', 'assets/music/普通战.mp3', 'assets/music/boss战.mp3')
    foreach ($file in $files + $dlls) {
        if (!(Test-Path -LiteralPath (Join-Path $package $file) -PathType Leaf)) {
            throw "Missing package file: $file"
        }
    }

    # Load the Qt modules and plugins with the native loader, without starting a GUI.
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class PackageLoader {
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
    public static extern IntPtr AddDllDirectory(string directory);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
    public static extern IntPtr LoadLibraryExW(string file, IntPtr reserved, uint flags);
}
'@
    if ([PackageLoader]::AddDllDirectory($package) -eq [IntPtr]::Zero) {
        throw [ComponentModel.Win32Exception]::new([Runtime.InteropServices.Marshal]::GetLastWin32Error())
    }
    # LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_USER_DIRS | LOAD_LIBRARY_SEARCH_SYSTEM32
    foreach ($dll in $dlls) {
        if ([PackageLoader]::LoadLibraryExW((Join-Path $package $dll), [IntPtr]::Zero, 0xD00) -eq [IntPtr]::Zero) {
            $errorInfo = [ComponentModel.Win32Exception]::new([Runtime.InteropServices.Marshal]::GetLastWin32Error())
            throw "Cannot load packaged ${dll}: $($errorInfo.Message)"
        }
    }
    Write-Host "Package files and DLL loading verified: $package"
}
