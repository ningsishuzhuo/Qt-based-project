#!/bin/bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
build_dir=build
out_dir=dist/FinalProjectQt-macos
qt_prefix=/Users/mkj/Qt/6.12.0/macos
while (($#)); do
    case "$1" in
        --build-dir) build_dir=${2:?missing value}; shift 2 ;;
        --out-dir) out_dir=${2:?missing value}; shift 2 ;;
        --qt-prefix) qt_prefix=${2:?missing value}; shift 2 ;;
        *) echo "Unknown argument: $1" >&2; exit 1 ;;
    esac
done
exe="$build_dir/final_project_qt"
[[ -f "$exe" ]] || { echo "Executable not found: $exe" >&2; exit 1; }
deploy="$qt_prefix/bin/macdeployqt"
if [[ ! -x "$deploy" ]]; then deploy=$(command -v macdeployqt) || { echo 'macdeployqt not found' >&2; exit 1; }; fi
# Refuse to remove paths that could contain the input or source tree.
python3 - "$out_dir" "$root" "$exe" <<'PY'
import os, sys
out, root, exe = map(os.path.realpath, sys.argv[1:])
if out == '/' or os.path.commonpath([out, root]) == out or os.path.commonpath([out, exe]) == out:
    raise SystemExit('Unsafe output directory')
PY
rm -rf -- "$out_dir"
bundle="$out_dir/FinalProjectQt.app"
mkdir -p "$bundle/Contents/MacOS"
cp "$exe" "$bundle/Contents/MacOS/final_project_qt"
cat > "$bundle/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict><key>CFBundleExecutable</key><string>final_project_qt</string><key>CFBundleIdentifier</key><string>org.qtport.finalproject</string><key>CFBundleName</key><string>FinalProjectQt</string><key>CFBundlePackageType</key><string>APPL</string></dict></plist>
PLIST
"$deploy" "$bundle" -always-overwrite
mkdir -p "$bundle/Contents/Resources"
cp -R "$root/assets" "$bundle/Contents/Resources/assets"
ln -s ../Resources/assets "$bundle/Contents/MacOS/assets"
codesign --force --deep --sign - "$bundle"
codesign --verify --deep --strict "$bundle"
for file in Type.ttf music/大厅.mp3 music/角色选择.mp3 music/普通战.mp3 music/boss战.mp3; do
    [[ -f "$bundle/Contents/MacOS/assets/$file" ]] || { echo "Missing asset: $file" >&2; exit 1; }
done
echo "Package verified: $bundle"
