#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
#
# Build the adapter archives that mi-pc-manager imports.
#
# Source layout:
#   adapters/packages/<id>/adapter.json, page.qml, README.md
#   adapters/drivers/<driver>/Makefile, *.c
#
# Output:
#   adapters/release/<id>-adapter-<version>.tar.gz
#   adapters/release/SHA256SUMS
#
# Usage:
#   ./build-packages.sh [--rebuild-drivers] [output-dir]
#
# The driver archives are kernel-version specific. On a fresh checkout the
# modules are built automatically if either .ko is missing. Pass
# --rebuild-drivers after a kernel update to force a rebuild.

set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
PKG_ROOT="$ROOT/adapters/packages"
DRIVER_ROOT="$ROOT/adapters/drivers"
MIFS_DIR="${XIAOMI_MIFS_DIR:-$DRIVER_ROOT/xiaomi-mifs-wmi}"
XMCC_DIR="${XIAOMI_XMCC_DIR:-$DRIVER_ROOT/xiaomi-xmcc-wmi}"
VERSION="${ADAPTER_VERSION:-1.0.0}"
REBUILD=0

if [[ "${1:-}" == "--rebuild-drivers" ]]; then
    REBUILD=1
    shift
fi
OUT_DIR="${1:-$ROOT/adapters/release}"
OUT_DIR="$(mkdir -p -- "$OUT_DIR" && cd -- "$OUT_DIR" && pwd)"

if ! command -v modinfo >/dev/null 2>&1; then
    echo "缺少 modinfo（Fedora 请安装 kmod）" >&2
    exit 1
fi
if ! command -v python3 >/dev/null 2>&1; then
    echo "缺少 python3" >&2
    exit 1
fi

if [[ "$REBUILD" -eq 1 ||
      ! -f "$MIFS_DIR/xiaomi-mifs-wmi.ko" ||
      ! -f "$XMCC_DIR/xiaomi_xmcc_wmi.ko" ]]; then
    echo "== 编译内核驱动（当前内核 $(uname -r)）=="
    make -C "$MIFS_DIR"
    make -C "$XMCC_DIR"
fi

build_one() {
    local id="$1"
    local driver_file="$2"
    local source_dir="$PKG_ROOT/$id"
    local stage
    stage="$(mktemp -d)"
    trap 'rm -rf -- "$stage"' RETURN

    mkdir -p "$stage/driver"
    cp -- "$source_dir/adapter.json" "$source_dir/page.qml" \
          "$source_dir/README.md" "$stage/"
    cp -- "$driver_file" "$stage/driver/$(basename -- "$driver_file")"

    local module_name
    module_name="$(python3 - "$stage/adapter.json" <<'PY'
import json, sys
print(json.load(open(sys.argv[1], encoding="utf-8"))["module_name"])
PY
)"
    local actual
    actual="$(modinfo -F name "$stage/driver/$(basename -- "$driver_file")" 2>/dev/null || true)"
    if [[ "$actual" != "$module_name" ]]; then
        echo "$id: 驱动模块名不匹配（实际=$actual，清单=$module_name）" >&2
        exit 1
    fi

    local ko_count
    ko_count="$(find "$stage/driver" -maxdepth 1 -type f -name '*.ko' | wc -l)"
    if [[ "$ko_count" -ne 1 ]]; then
        echo "$id: driver 目录需要且只能有一个 .ko（当前 $ko_count）" >&2
        exit 1
    fi

    local archive
    archive="$OUT_DIR/$id-adapter-$VERSION.tar.gz"
    tar -C "$stage" --owner=0 --group=0 --numeric-owner \
        -czf "$archive" adapter.json page.qml README.md driver
    echo "已生成：$archive"
}

build_one xiaomi-tm2307 "$MIFS_DIR/xiaomi-mifs-wmi.ko"
build_one xiaomi-tm2426 "$XMCC_DIR/xiaomi_xmcc_wmi.ko"

(
    cd "$OUT_DIR"
    printf '%s\n' "$(uname -r)" > KERNEL
    sha256sum xiaomi-tm2307-adapter-"$VERSION".tar.gz \
              xiaomi-tm2426-adapter-"$VERSION".tar.gz > SHA256SUMS
)

echo
echo "适配器包（当前内核 $(uname -r)）："
ls -lh "$OUT_DIR"/xiaomi-tm*-adapter-"$VERSION".tar.gz
