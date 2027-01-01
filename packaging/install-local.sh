#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
#
# Install the root-owned pieces used by the on-demand kernel control flow:
#   - privileged helper (pkexec)
#   - helpers for installing adapter packages
#   - polkit policy
#   - mi-pc-manager-lock.service template (installed by the helper only while locked)
#   - SELinux file-context policy for loading adapter modules from the boot service
#   - empty adapter/module directories
#
# Hardware adapters are NOT built into this software and are NOT installed
# by default. Pass adapter .tar.gz packages as arguments to install them, or
# import them from the application. Nothing is loaded into the kernel here.
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"
HELPER_PATH="/usr/libexec/mi-pc-manager-helper"
PACKAGE_HELPER_PATH="/usr/libexec/mi-pc-manager-package"
ADAPTER_DIR="/usr/lib/mi-pc-manager/adapters"
MODULE_DIR="/usr/lib/mi-pc-manager/modules"
SERVICE_TEMPLATE="/usr/lib/mi-pc-manager/mi-pc-manager-lock.service"
SERVICE_FILE="/etc/systemd/system/mi-pc-manager-lock.service"
LOCK_FILE="/var/lib/mi-pc-manager/locked-adapter"
SELINUX_POLICY_DIR="/usr/share/selinux/packages/targeted"
SELINUX_POLICY_FILE="$SELINUX_POLICY_DIR/mi-pc-manager.pp"

install_selinux_policy() {
    if ! command -v semodule >/dev/null 2>&1 ||
       ! command -v restorecon >/dev/null 2>&1; then
        echo "警告：缺少 policycoreutils，未安装 SELinux 策略" >&2
        return 0
    fi
    if command -v selinuxenabled >/dev/null 2>&1 && ! selinuxenabled; then
        echo "SELinux 未启用，跳过 SELinux 策略安装"
        return 0
    fi
    if ! command -v checkmodule >/dev/null 2>&1 ||
       ! command -v semodule_package >/dev/null 2>&1; then
        echo "警告：缺少 checkpolicy，未安装 SELinux 策略" >&2
        return 0
    fi

    local tmpdir
    tmpdir="$(mktemp -d)"
    if ! checkmodule -M -m -o "$tmpdir/mi_pc_manager.mod" \
            "$REPO_DIR/selinux/mi_pc_manager.te" ||
       ! semodule_package -o "$tmpdir/mi-pc-manager.pp" \
            -m "$tmpdir/mi_pc_manager.mod" \
            -f "$REPO_DIR/selinux/mi_pc_manager.fc"; then
        echo "警告：无法编译 SELinux 策略模块" >&2
        rm -rf "$tmpdir"
        return 0
    fi
    install -d -m 0755 -o root -g root "$SELINUX_POLICY_DIR"
    install -m 0644 -o root -g root "$tmpdir/mi-pc-manager.pp" \
        "$SELINUX_POLICY_FILE"
    rm -rf "$tmpdir"
    if ! semodule -i "$SELINUX_POLICY_FILE" >/dev/null 2>&1; then
        echo "警告：无法加载 SELinux 策略模块，开机锁定可能需要手动授权" >&2
        return 0
    fi
    restorecon -RF "$MODULE_DIR" >/dev/null 2>&1 || true
}

if [[ "${EUID}" -ne 0 ]]; then
    echo "请用 sudo 运行：sudo bash packaging/install-local.sh [适配器包.tar.gz ...]" >&2
    exit 1
fi

if ! command -v python3 >/dev/null 2>&1; then
    echo "缺少 python3（适配器包导入和开机加载需要）" >&2
    exit 1
fi

if ! command -v modinfo >/dev/null 2>&1; then
    echo "缺少 modinfo（请安装 kmod）" >&2
    exit 1
fi

for package in "$@"; do
    if [[ ! -f "$package" ]]; then
        echo "找不到适配器包：$package" >&2
        exit 1
    fi
done

install -d -m 0755 -o root -g root /usr/libexec
install -m 0755 -o root -g root "$REPO_DIR/helper/mi-pc-manager-helper" \
    "$HELPER_PATH"
install -m 0755 -o root -g root "$REPO_DIR/helper/mi-pc-manager-package" \
    "$PACKAGE_HELPER_PATH"

install -d -m 0755 -o root -g root "$ADAPTER_DIR" "$MODULE_DIR"
install -d -m 0755 -o root -g root /var/lib/mi-pc-manager

install -d -m 0755 -o root -g root /usr/share/polkit-1/actions
install -m 0644 -o root -g root \
    "$REPO_DIR/helper/io.github.mangogong.mipcmanager.policy" \
    /usr/share/polkit-1/actions/io.github.mangogong.mipcmanager.policy

install -m 0644 -o root -g root \
    "$REPO_DIR/packaging/mi-pc-manager-lock.service" \
    "$SERVICE_TEMPLATE"

install_selinux_policy

# Migrate the earlier local-install layout. The app prefers /usr/libexec;
# leaving the old helper around only risks confusion.
rm -f /usr/local/libexec/mi-pc-manager-helper

if command -v systemctl >/dev/null 2>&1; then
    # The service exists only while an adapter is locked.
    systemctl disable --now mi-pc-manager-lock.service >/dev/null 2>&1 || true
    rm -f -- "$SERVICE_FILE"
    rm -f -- /etc/systemd/system/multi-user.target.wants/mi-pc-manager-lock.service
    if [[ -f "$LOCK_FILE" && -f "$SERVICE_TEMPLATE" ]]; then
        install -m 0644 -o root -g root "$SERVICE_TEMPLATE" "$SERVICE_FILE"
    fi
    systemctl daemon-reload || true
    if [[ -f "$LOCK_FILE" && -f "$SERVICE_FILE" ]]; then
        if ! systemctl enable mi-pc-manager-lock.service >/dev/null 2>&1; then
            echo "警告：当前有锁定状态，但未能启用 mi-pc-manager-lock.service" >&2
        fi
    fi
fi

for package in "$@"; do
    absolute="$(readlink -f -- "$package")"
    "$HELPER_PATH" install-adapter "$absolute"
done

echo "已安装："
echo "  $HELPER_PATH"
echo "  $PACKAGE_HELPER_PATH"
echo "  /usr/share/polkit-1/actions/io.github.mangogong.mipcmanager.policy"
echo "  $SERVICE_TEMPLATE（开机服务模板）"
if [[ -f "$SELINUX_POLICY_FILE" ]]; then
    echo "  $SELINUX_POLICY_FILE（SELinux 文件上下文策略）"
fi
echo "  $ADAPTER_DIR（适配器包）"
echo "  $MODULE_DIR（适配器驱动）"
echo
echo "没有自动加载任何内核模块。请启动应用，在「适配」页导入适配器包并点击“开启锁定”。"
echo "只有开启锁定时，helper 才会把开机服务安装到 /etc/systemd/system 并启用；"
echo "解除锁定会把它停用并删除。锁定状态会保存到 /var/lib/mi-pc-manager/locked-adapter，"
echo "重启不会解除锁定；只有解除锁定才会恢复原厂驱动并移除开机服务。"
