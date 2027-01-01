#!/bin/sh
# Builds dist/drain-VERSION-linux-x86_64.tar.gz. Usage: tools/pack_linux.sh PROGRAM TERMINAL_PROGRAM LIBWGPU_NATIVE
set -eu
version=$(sed -n 's/^ *version: "\(.*\)"/\1/p' package.blood | head -1)
name=drain-$version-linux-x86_64
out=dist/$name
rm -rf "$out"
mkdir -p "$out"
cp "$1" "$out/drain"
cp "$2" "$out/drain-cli"
cp "$3" "$out/libwgpu_native.so"
# The checks run the program from its own folder too.
cp "$3" "$(dirname "$1")/"
cp brand/png/color/drain-256.png "$out/drain.png"
cp LICENSE docs/LICENSES.txt docs/LICENSE-wgpu-native.txt docs/GUIDE.md "$out/"
cat > "$out/install.sh" <<'EOF'
#!/bin/sh
# Copies Drain to ~/.local and adds it to the application menu. No root needed.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
lib="$HOME/.local/lib/drain"
data=${XDG_DATA_HOME:-$HOME/.local/share}
mkdir -p "$lib" "$HOME/.local/bin" "$data/applications" "$data/icons/hicolor/256x256/apps"
install -m 755 "$here/drain" "$here/drain-cli" "$here/libwgpu_native.so" "$lib/"
ln -sf "$lib/drain" "$HOME/.local/bin/drain"
ln -sf "$lib/drain-cli" "$HOME/.local/bin/drain-cli"
install -m 644 "$here/drain.png" "$data/icons/hicolor/256x256/apps/drain.png"
cat > "$data/applications/drain.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Drain
Comment=Find and clean the build files of your projects
Exec="$lib/drain"
Icon=drain
Categories=Development;Utility;
DESKTOP
echo "Installed. Open Drain from the application menu, or run drain-cli in a terminal."
EOF
chmod +x "$out/install.sh" "$out/drain" "$out/drain-cli"
tar -C dist -czf "dist/$name.tar.gz" "$name"
ls -l "dist/$name.tar.gz"
