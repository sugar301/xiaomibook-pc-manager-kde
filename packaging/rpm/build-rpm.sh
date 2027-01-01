#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
#
# Build the generic application RPM. Hardware adapters are not included.
#
# Requirements (Fedora):
#   sudo dnf install rpm-build rpmdevtools \
#       checkpolicy policycoreutils \
#       qt6-qtbase-devel qt6-qtdeclarative-devel layer-shell-qt-devel
#
# Usage:
#   ./build-rpm.sh [--nodeps]
#
# Environment:
#   RPMBUILD_TOPDIR   rpmbuild scratch directory (default /tmp/mi-pc-manager-rpmbuild)
#   RPMBUILD          rpmbuild executable
#   DIST_DIR          output directory (default <repo>/dist)

set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
APP_DIR="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
SPEC="$SCRIPT_DIR/mi-pc-manager.spec"
VERSION="$(awk '/^Version:[[:space:]]*/ {print $2; exit}' "$SPEC")"
NAME="$(awk '/^Name:[[:space:]]*/ {print $2; exit}' "$SPEC")"
TOP="${RPMBUILD_TOPDIR:-/tmp/mi-pc-manager-rpmbuild}"
OUT_DIR="${DIST_DIR:-$APP_DIR/dist}"
RPMBUILD="${RPMBUILD:-rpmbuild}"
NODEPS=0
RPMBUILD_ARGS=()

if [[ "${1:-}" == "--nodeps" ]]; then
    NODEPS=1
fi
if [[ "$NODEPS" -eq 1 ]]; then
    RPMBUILD_ARGS+=(--nodeps)
fi

if ! command -v "$RPMBUILD" >/dev/null 2>&1; then
    echo "找不到 rpmbuild；请先安装 rpm-build（Fedora：sudo dnf install rpm-build）。" >&2
    exit 1
fi

mkdir -p "$TOP"/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS} "$OUT_DIR"

# The source archive deliberately contains the userspace application only.
# Adapter packages and kernel drivers live under adapters/ and are not bundled in the RPM.
mkdir -p "$TOP/SOURCES"
tar -C "$APP_DIR" \
    --exclude='__pycache__' --exclude='*.pyc' --exclude='*.o' \
    --exclude='moc_*' --exclude='qrc_*' \
    --transform="s,^,$NAME-$VERSION/," \
    -czf "$TOP/SOURCES/$NAME-$VERSION.tar.gz" \
    LICENSE README.md NOTICE AGENTS.md mi-pc-manager.pro resources.qrc \
    assets helper packaging selinux src

"$RPMBUILD" \
    --define "_topdir $TOP" \
    --define "_sourcedir $TOP/SOURCES" \
    --define "_rpmdir $TOP/RPMS" \
    --define "_srcrpmdir $TOP/SRPMS" \
    --define "_builddir $TOP/BUILD" \
    "${RPMBUILD_ARGS[@]}" \
    -ba "$SPEC"

find "$TOP/RPMS" "$TOP/SRPMS" -maxdepth 3 -type f -name '*.rpm' -exec cp -v -- {} "$OUT_DIR" \;
