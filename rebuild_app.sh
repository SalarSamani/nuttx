#!/bin/bash
# rebuild_app.sh — rebuild a user app and update ~/super_ibex/disk.img
#
# Usage:
#   ./rebuild_app.sh <appname>          # rebuild one app
#   ./rebuild_app.sh                    # rebuild all apps in bin/
#
# After this runs, start the sim:
#   cd ~/super_ibex && ./build/lowrisc_ibex_ibex_simple_system_0/sim-verilator/Vibex_simple_system --meminit=ram,$HOME/nuttxspace/nuttx/nuttx

set -e

NUTTX_DIR="$HOME/nuttxspace/nuttx"
APPS_DIR="$HOME/nuttxspace/apps"
DISK_IMG="$HOME/super_ibex/disk.img"
MNT="$HOME/super_ibex/mnt"
APP="$1"
BOARD_CONFIG="super-ibex:knsh-supersv32"

# ── 1. Rebuild kernel from scratch (distclean + reconfigure so defconfig
#       changes always take effect; crt0 lives here, must be exported) ───────
echo "==> Cleaning kernel (distclean)..."
make distclean -C "$NUTTX_DIR" --no-print-directory

echo "==> Configuring kernel: $BOARD_CONFIG ..."
(cd "$NUTTX_DIR" && ./tools/configure.sh "$BOARD_CONFIG")

echo "==> Building kernel..."
make -j$(nproc) -C "$NUTTX_DIR" --no-print-directory

# ── 2. Export kernel headers ─────────────────────────────────────────────────
echo "==> Exporting kernel..."
make export -C "$NUTTX_DIR" --no-print-directory

# ── 3. Re-import into apps and rebuild ───────────────────────────────────────
echo "==> Importing into apps..."
cd "$APPS_DIR"
./tools/mkimport.sh -z -x "$NUTTX_DIR"/nuttx-export-*.tar.gz

if [ -n "$APP" ]; then
    echo "==> Rebuilding app: $APP"
    touch "$APPS_DIR/examples/$APP/${APP}_main.c" 2>/dev/null || true
fi

make import --no-print-directory

# ── 4. Check the binary exists ───────────────────────────────────────────────
if [ -n "$APP" ]; then
    BIN="$APPS_DIR/bin/$APP"
    if [ ! -f "$BIN" ]; then
        echo "ERROR: $BIN not found after build"
        exit 1
    fi
    echo "==> Built: $(riscv64-unknown-elf-size $BIN)"
fi

# ── 5. Mount disk, copy binaries, unmount ────────────────────────────────────
echo "==> Mounting disk image..."
fusermount -u "$MNT" 2>/dev/null || true
mkdir -p "$MNT"

lfs-fuse --block_size=512 --block_count=16384 \
         --name_max=32 --disk_version=2.0 \
         "$DISK_IMG" "$MNT" &
LFS_PID=$!
sleep 2

if [ -n "$APP" ]; then
    echo "==> Copying $APP to disk..."
    cp "$APPS_DIR/bin/$APP" "$MNT/system/bin/$APP"
else
    echo "==> Copying all apps to disk..."
    for f in "$APPS_DIR/bin/"*; do
        name=$(basename "$f")
        echo "    $name"
        cp "$f" "$MNT/system/bin/$name"
    done
fi

fusermount -u "$MNT"
sync
echo "==> Done. Run the sim:"
echo "    cd ~/super_ibex && ./build/lowrisc_ibex_ibex_simple_system_0/sim-verilator/Vibex_simple_system --meminit=ram,\$HOME/nuttxspace/nuttx/nuttx"
