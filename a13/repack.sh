#!/usr/bin/env bash
# Put a new kernel and device tree into a boot.img that already boots.
# Usage: repack.sh <base boot.img> <Image> <dtb> <output dir>
# Keeps the base image's ramdisk, command line and OS version.
set -euo pipefail
base=$(realpath "$1"); image=$(realpath "$2"); dtb=$(realpath "$3"); out=$(realpath -m "$4")
tools=$(mktemp -d); work=$(mktemp -d)
git clone -q --depth 1 https://github.com/LineageOS/android_system_tools_mkbootimg "$tools/mk"
git clone -q --depth 1 https://github.com/LineageOS/android_external_avb "$tools/avb"
python3 "$tools/mk/unpack_bootimg.py" --boot_img "$base" --out "$work" --format=mkbootimg -0 > "$work/args"
mapfile -d '' args < "$work/args"
cp "$image" "$work/kernel"
# The A13 boot.img holds the device tree inside a one-entry dt_table
python3 - "$dtb" "$work/dtb" <<'PY'
import struct, sys
d = open(sys.argv[1], 'rb').read()
head = struct.pack('>8I', 0xd7b7ab1e, 64 + len(d), 32, 32, 1, 32, 2048, 0)
entry = struct.pack('>8I', len(d), 64, 0, 0, 0, 0xff, 0, 0)
open(sys.argv[2], 'wb').write(head + entry + d)
PY
mkdir -p "$out"
python3 "$tools/mk/mkbootimg.py" "${args[@]}" -o "$out/boot.img"
size=$(stat -c %s "$out/boot.img"); part=$(stat -c %s "$base"); max=$((part - 69632))
echo "boot.img: $size bytes, limit $max"
if [ "$size" -gt "$max" ]; then
  echo "::error::boot.img is $((size - max)) bytes too big. Shrink the kernel config."
  exit 1
fi
python3 "$tools/avb/avbtool.py" add_hash_footer --image "$out/boot.img" \
  --partition_name boot --partition_size "$part"
tar -H ustar -C "$out" -cf "$out/boot.tar" boot.img
