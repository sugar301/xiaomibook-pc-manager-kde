#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
# Bind Xiaomi / RedmiBook dedicated WMI keys in KDE Plasma 6:
#   - Top-right key (KEY_PROG1 / Launch (1)) -> Mi PC Manager Quick Panel (--toggle)
#   - Fn+F8 Smart Hub (KEY_PROG2 / Launch (2)) -> Mi PC Manager Main Window
#   - Fn+F7 XiaoAI (KEY_SEARCH / Search) -> works out-of-the-box with KRunner
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
APP_DIR="$HOME/.local/share/applications"
mkdir -p "$APP_DIR"

install_desktop() {
    local name="$1"
    local args="$2"
    local src="${SCRIPT_DIR}/${name}"
    local dst="${APP_DIR}/${name}"
    if [[ ! -f "$src" ]]; then
        src="/usr/share/applications/${name}"
    fi
    if [[ ! -f "$src" ]]; then
        echo "找不到桌面文件：$name" >&2
        return 1
    fi
    cp "$src" "$dst"
    if [[ ! -x /usr/local/bin/mi-pc-manager && ! -x /usr/bin/mi-pc-manager ]]; then
        local local_bin
        local_bin="$(cd "${SCRIPT_DIR}/.." && pwd)/mi-pc-manager"
        if [[ -x "$local_bin" ]]; then
            sed -i "s|^Exec=.*|Exec=${local_bin}${args}|" "$dst"
        fi
    elif [[ -x /usr/bin/mi-pc-manager && ! -x /usr/local/bin/mi-pc-manager ]]; then
        sed -i "s|/usr/local/bin/mi-pc-manager|/usr/bin/mi-pc-manager|g" "$dst"
    fi
}

install_desktop "mi-pc-manager.desktop" " --toggle"
install_desktop "mi-pc-manager-hub.desktop" ""

kwriteconfig6 --file kglobalshortcutsrc --group "services" --group "mi-pc-manager.desktop" --key "_launch" "Launch (1)"
kwriteconfig6 --file kglobalshortcutsrc --group "services" --group "mi-pc-manager-hub.desktop" --key "_launch" "Launch (2)"
update-desktop-database "$APP_DIR" 2>/dev/null || true
kbuildsycoca6 2>/dev/null || true
systemctl --user restart plasma-kglobalaccel.service 2>/dev/null || true

echo "已绑定小米热键："
echo "  - 右上角专属键 (Launch (1) / KEY_PROG1) -> 快捷控制浮窗"
echo "  - Fn+F8 Smart Hub (Launch (2) / KEY_PROG2) -> 小米电脑管家主窗口"
echo "  - Fn+F7 小爱 (Search / KEY_SEARCH) -> KDE KRunner（原生生效，可在系统设置改绑）"
