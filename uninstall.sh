#!/bin/bash
# Removes micfix from a Sikarugir wrapper.
# Usage: ./uninstall.sh /path/to/YourWrapper.app
set -e
APP="${1%/}"
PL="$APP/Contents/Info.plist"
[ -f "$PL" ] || { echo "Usage: ./uninstall.sh /path/to/YourWrapper.app"; exit 1; }
pkill -f wine 2>/dev/null || true
OLD="$(plutil -extract "CLI Custom Commands" raw -o - "$PL" 2>/dev/null || true)"
NEW="$(echo "$OLD" | sed -E 's#(; )?export DYLD_INSERT_LIBRARIES="[^"]*micfix[^"]*"##; s#^; ##')"
plutil -replace "CLI Custom Commands" -string "$NEW" "$PL"
rm -f "$APP/Contents/Frameworks/micfix.dylib"
codesign --force --deep -s - "$APP" || echo "Re-signing failed; see README (App Management)."
echo "micfix removed."
