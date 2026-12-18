#!/bin/bash
# Builds micfix.dylib (universal: Apple Silicon + Intel). Needs Xcode Command Line Tools.
set -e
cd "$(dirname "$0")"
clang -O2 -arch x86_64 -arch arm64 -dynamiclib micfix.c \
    -framework AudioToolbox -framework CoreAudio -o micfix.dylib
codesign --force -s - micfix.dylib
echo "Built micfix.dylib"
