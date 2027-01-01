#!/bin/sh
# Builds out/Drain.app and dist/drain-VERSION-macos-arm64.zip. Usage: tools/pack_macos.sh PROGRAM TERMINAL_PROGRAM
set -eu
version=$(sed -n 's/^ *version: "\(.*\)"/\1/p' package.blood | head -1)
app=out/Drain.app
rm -rf "$app" out/drain.iconset
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" out/drain.iconset dist
cp "$1" "$app/Contents/MacOS/drain"
cp "$2" "$app/Contents/MacOS/drain-cli"
for n in 16 32 128 256; do
    cp "brand/png/color/drain-$n.png" "out/drain.iconset/icon_${n}x$n.png"
done
cp brand/png/color/drain-32.png out/drain.iconset/icon_16x16@2x.png
cp brand/png/color/drain-64.png out/drain.iconset/icon_32x32@2x.png
cp brand/png/color/drain-256.png out/drain.iconset/icon_128x128@2x.png
iconutil -c icns out/drain.iconset -o "$app/Contents/Resources/drain.icns"
cp LICENSE docs/LICENSES.txt "$app/Contents/Resources/"
cat > "$app/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key><string>io.github.devmodee.drain</string>
    <key>CFBundleName</key><string>Drain</string>
    <key>CFBundleExecutable</key><string>drain</string>
    <key>CFBundleIconFile</key><string>drain</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>$version</string>
    <key>CFBundleVersion</key><string>$version</string>
    <key>LSMinimumSystemVersion</key><string>15.0</string>
    <key>LSUIElement</key><true/>
    <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
EOF
# Apple Silicon only runs signed programs. This signature names nobody.
codesign --force --sign - "$app/Contents/MacOS/drain-cli"
codesign --force --sign - "$app"
codesign --verify --strict "$app"
ditto -c -k --keepParent "$app" "dist/drain-$version-macos-arm64.zip"
ls -l dist
