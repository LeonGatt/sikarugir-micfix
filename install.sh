#!/bin/bash
# Installs micfix into a Sikarugir wrapper.
# Usage: ./install.sh /path/to/YourWrapper.app
# Tip: type "./install.sh " and drag the wrapper from Finder into Terminal.
set -e
APP="${1%/}"
if [ -z "$APP" ] || [ ! -f "$APP/Contents/Info.plist" ] || [ ! -d "$APP/Contents/SharedSupport/prefix" ]; then
    echo "Usage: ./install.sh /path/to/YourWrapper.app  (a Sikarugir wrapper)"; exit 1
fi
DIR="$(cd "$(dirname "$0")" && pwd)"
PL="$APP/Contents/Info.plist"
DYLIB="$APP/Contents/Frameworks/micfix.dylib"

if [ ! -f "$DIR/micfix.dylib" ]; then
    echo "micfix.dylib not found, building it..."
    "$DIR/build.sh"
fi

echo "1/5 Closing Wine..."
pkill -f wine 2>/dev/null || true
sleep 1

echo "2/5 Copying micfix.dylib into the wrapper..."
xattr -dr com.apple.quarantine "$DIR" 2>/dev/null || true
mkdir -p "$APP/Contents/Frameworks"
cp "$DIR/micfix.dylib" "$DYLIB"
codesign --force -s - "$DYLIB" >/dev/null

echo "3/5 Setting the wrapper to load it (Configure > Unix Commands)..."
LINE="export DYLD_INSERT_LIBRARIES=\"$DYLIB\""
OLD="$(plutil -extract "CLI Custom Commands" raw -o - "$PL" 2>/dev/null || true)"
if [ -z "$OLD" ]; then
    NEW="$LINE"
elif echo "$OLD" | grep -q micfix; then
    NEW="$(echo "$OLD" | sed -E 's#export DYLD_INSERT_LIBRARIES="[^"]*micfix[^"]*"#'"$(printf '%s' "$LINE" | sed 's/[&#]/\\&/g')"'#')"
else
    NEW="$OLD; $LINE"
fi
plutil -replace "CLI Custom Commands" -string "$NEW" "$PL"

echo "4/5 Pointing the bundle at the real launcher so it can be signed..."
if [ -f "$APP/Contents/MacOS/Sikarugir" ] && [ ! -L "$APP/Contents/MacOS/Sikarugir" ]; then
    plutil -replace CFBundleExecutable -string Sikarugir "$PL"
fi

echo "5/5 Signing the wrapper..."
if ! codesign --force --deep -s - "$APP"; then
    echo
    echo "Signing failed. Open System Settings > Privacy & Security > App Management,"
    echo "allow Terminal, quit and reopen Terminal, then run this script again."
    exit 1
fi
echo
echo "Done. Start the wrapper, allow microphone access if macOS asks, then test it,"
echo "for example in Steam > Settings > Voice > Test microphone."
