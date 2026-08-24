#!/bin/bash
set -euo pipefail

SRC="$(pwd)"
BUILD="/tmp/m1ap_fb"
CC="$HOME/m1ap_toolchain/gp2-s7-mipsel-lg-gcc-4.3.2-glibc-2.9-nptl/bin/mipsel-lg-linux-gnu-gcc"

TARGET_SIZE=2097153

rm -rf "$BUILD"
mkdir -p "$BUILD"
cp -a "$SRC/"* "$BUILD/"
cd "$BUILD"

echo "Building SLOPBREW Launcher..."
"$CC" -std=gnu99 -I"$BUILD/include" -I"$BUILD/include/directfb" \
  -L"$HOME/m1ap_toolchain/_libs" \
  -Wl,-rpath-link,"$HOME/m1ap_toolchain/_libs" \
  "$BUILD/main.c" -o "$BUILD/build" \
  -ldirectfb -ldirect -llgncopenapi

# Get current file size
CURRENT_SIZE=$(stat -c%s "$BUILD/build" 2>/dev/null || stat -f%z "$BUILD/build" 2>/dev/null)
echo "Current executable size: $CURRENT_SIZE bytes"

if [ $CURRENT_SIZE -lt $TARGET_SIZE ]; then
    PAD_SIZE=$((TARGET_SIZE - CURRENT_SIZE))
    echo "Padding executable by $PAD_SIZE bytes to reach $TARGET_SIZE bytes..."
    
    # Create a temporary file with zeros
    dd if=/dev/zero of="$BUILD/padding.bin" bs=1 count=$PAD_SIZE 2>/dev/null
    
    # Append padding to the executable
    cat "$BUILD/build" "$BUILD/padding.bin" > "$BUILD/build.padded"
    mv "$BUILD/build.padded" "$BUILD/build"
    
    rm "$BUILD/padding.bin"
    
    NEW_SIZE=$(stat -c%s "$BUILD/build" 2>/dev/null || stat -f%z "$BUILD/build" 2>/dev/null)
    echo "New executable size: $NEW_SIZE bytes"
elif [ $CURRENT_SIZE -gt $TARGET_SIZE ]; then
    echo "WARNING: Executable is already larger ($CURRENT_SIZE bytes) than target ($TARGET_SIZE bytes)"
    echo "Cannot pad to smaller size. File will remain as is."
else
    echo "Executable is already exactly $TARGET_SIZE bytes!"
fi

# Copy to source directory
cp "$BUILD/build" "$SRC/"
echo "Build succeeded: $SRC/build"
echo "Final size: $(stat -c%s "$SRC/build" 2>/dev/null || stat -f%z "$SRC/build" 2>/dev/null) bytes"
