#!/bin/bash
# rebuild_app.sh — full clean build for super-ibex:knsh (nuttxspace32)
#
# Usage:
#   ./rebuild_app.sh
#
# Runs: distclean, configure, kernel build, export, apps build, disk image.

set -euo pipefail

NUTTX_DIR="$HOME/nuttxspace32/nuttx"
APPS_DIR="$HOME/nuttxspace32/apps"
DISK_IMG="$HOME/super_ibex/disk.img"
MNT="$HOME/super_ibex/mnt"


# ── 1. Clean + configure ─────────────────────────────────────────────────────
echo "==> distclean + configure super-ibex:knsh"
cd "$NUTTX_DIR"
make distclean
./tools/configure.sh -l super-ibex:knsh

# ── 2. Build kernel ──────────────────────────────────────────────────────────
echo "==> Building kernel..."
make -j$(nproc)

# ── 3. Export kernel headers ─────────────────────────────────────────────────
echo "==> Exporting kernel headers..."
make export

# ── 4. Build user-space apps ─────────────────────────────────────────────────
echo "==> Building user apps..."
cd "$APPS_DIR"
./tools/mkimport.sh -z -x "$NUTTX_DIR"/nuttx-export-*.tar.gz
make import

echo "==> App binaries:"
ls -la bin/mmutest

# ── 5. Create fresh 8 MiB littlefs disk image ────────────────────────────────
echo "==> Creating disk image..."
cd "$HOME/super_ibex"
fusermount -u "$MNT" 2>/dev/null || true
rm -f "$DISK_IMG"
truncate -s 8M "$DISK_IMG"
mkdir -p "$MNT" /tmp/lfs_dummy

lfs-fuse --format \
         --block_size=512 --block_count=16384 \
         --name_max=32 --disk_version=2.0 \
         "$DISK_IMG" /tmp/lfs_dummy

# ── 6. Mount, populate, unmount ───────────────────────────────────────────────
echo "==> Populating disk image..."
lfs-fuse --block_size=512 --block_count=16384 \
         --name_max=32 --disk_version=2.0 \
         "$DISK_IMG" "$MNT" &
LFS_PID=$!
sleep 2

mkdir -p "$MNT/system/bin" \
         "$MNT/data" \
         "$MNT/dev" \
         "$MNT/proc" \
         "$MNT/tmp"

# init (CONFIG_INIT_FILEPATH) execs /system/bin/mmutest.
cp "$APPS_DIR/bin/mmutest" "$MNT/system/bin/mmutest"

echo "==> Disk contents:"
ls -la "$MNT/system/bin/"

fusermount -u "$MNT"
sync

echo "==> Done."
