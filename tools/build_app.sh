#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
APP_DIR="$ROOT_DIR/build/TRAODViewer.app"
MACOS_DIR="$APP_DIR/Contents/MacOS"
RES_DIR="$APP_DIR/Contents/Resources"

mkdir -p "$MACOS_DIR" "$RES_DIR"

clang -O2 -Wall -Wextra -DGL_SILENCE_DEPRECATION \
    -I/opt/homebrew/include -I/opt/homebrew/include/SDL2 -D_THREAD_SAFE \
    "$ROOT_DIR/tools/level_viewer.c" \
    "$ROOT_DIR/tools/viewer_ui.c" \
    -o "$MACOS_DIR/TRAODViewer" \
    -L/opt/homebrew/lib -lSDL2 -framework OpenGL -lm

cat > "$APP_DIR/Contents/Info.plist" << 'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key>
    <string>en</string>
    <key>CFBundleExecutable</key>
    <string>TRAODViewer</string>
    <key>CFBundleIconFile</key>
    <string>AppIcon</string>
    <key>CFBundleIdentifier</key>
    <string>com.traod.levelviewer</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>TRAOD Level Viewer</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>0.1.0</string>
    <key>CFBundleVersion</key>
    <string>1</string>
    <key>NSHighResolutionCapable</key>
    <true/>
</dict>
</plist>
EOF

if [ -f "$ROOT_DIR/logo.jpg" ]; then
    TMP_ICON_DIR="$ROOT_DIR/build/tmp_icon"
    rm -rf "$TMP_ICON_DIR"
    mkdir -p "$TMP_ICON_DIR"
    sips -z 128 128 -s format png "$ROOT_DIR/logo.jpg" --out "$TMP_ICON_DIR/128.png" >/dev/null
    sips -z 256 256 -s format png "$ROOT_DIR/logo.jpg" --out "$TMP_ICON_DIR/256.png" >/dev/null
    sips -z 512 512 -s format png "$ROOT_DIR/logo.jpg" --out "$TMP_ICON_DIR/512.png" >/dev/null
    sips -z 1024 1024 -s format png "$ROOT_DIR/logo.jpg" --out "$TMP_ICON_DIR/1024.png" >/dev/null
    python3 - "$TMP_ICON_DIR" "$RES_DIR/AppIcon.icns" << 'PYEOF'
import os, struct, sys
d, out = sys.argv[1], sys.argv[2]
chunks = []
for tag, name in [(b"ic07", "128.png"), (b"ic08", "256.png"), (b"ic09", "512.png"), (b"ic10", "1024.png")]:
    data = open(os.path.join(d, name), "rb").read()
    chunks.append(tag + struct.pack(">I", 8 + len(data)) + data)
body = b"".join(chunks)
with open(out, "wb") as f:
    f.write(b"icns" + struct.pack(">I", 8 + len(body)) + body)
PYEOF
    rm -rf "$TMP_ICON_DIR"
fi

for res in paris1_scene.bin rain_tex.bin paris1_cln.bin paris1_music.wav paris1_ambience.wav paris1_lights.bin lara_rig.bin; do
    if [ -f "$ROOT_DIR/build/$res" ]; then
        ln -sf "$ROOT_DIR/build/$res" "$RES_DIR/$res"
    fi
done

touch "$APP_DIR"
codesign --force --deep --sign - "$APP_DIR"
echo "Built and signed: $APP_DIR"
