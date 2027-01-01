# xiaomi-xmcc-wmi（REDMI Book Pro 14 2026 / TM2426）

基于对 REDMI Book Pro 14 2026 ACPI `SSDT`（`XMCC1806`）的反编译分析编写的独立内核模块，
面向 **REDMI Book Pro 14 2026（TM2426）**。后续可整理为补丁合入 Linux 主线
`drivers/platform/x86/bitland-mifs-wmi.c`。

- 许可证：**GPL-2.0-or-later**（详见 `COPYING`）
- 模块名：`xiaomi_xmcc_wmi`
- 文件：`xiaomi_xmcc_wmi.ko`
- DMI 限制：`XIAOMI` + `REDMI Book Pro 14 2026`；在未匹配的机型上会记录日志后继续尝试
  WMI GUID 匹配（适配器清单本身还会做 DMI 校验）

## 已实现功能

1. **修复性能模式 (`platform_profile`)**：
   - 使用 TM2426 真实的 `WMAA 0x0800` 枚举值：
     - `low-power` ↔ `0x02`（同时兼容读取 `0x0A`）
     - `balanced` ↔ `0x09`（同时兼容读取 `0x05~0x08`）
     - `performance` ↔ 插电 `0x04` / 电池 `0x03`（同时兼容读取 `0x03`/`0x04`）
   - 修复 `/sys/firmware/acpi/platform_profile` 报 `-EINVAL` 以及 KDE 无法切到
     `performance` 的问题。
2. **标准电池充电上限保护 (`WMAA 0x1000 / 0x02`)**：
   - 通过内核标准 `power_supply_register_extension()` 在
     `/sys/class/power_supply/BAT0/` 下暴露：
     - `charge_control_end_threshold`：支持 **40 / 50 / 60 / 70 / 80 / 90 / 100%**
     - `charge_types`：`Standard` (100%) / `Long_Life` (80%)
   - KDE 电源设置、UPower 和 `mi-pc-manager` 均可原生控制。
3. **标准麦克风静音指示灯 (`WMAA 0x0A00 / 0x05`) 与键盘背光状态同步 (`EV20 0x05`)**：
   - 注册标准 Linux LED 设备 `/sys/class/leds/xiaomi::micmute`，默认绑定
     `audio-micmute` 触发器，PipeWire / ALSA 切换静音时内核自动开关键盘指示灯
     （免 `sudo`），并抑制固件写 `MIUT` 后自触发的 `EV20 0x21` 回声事件。
   - 暴露只读 `kbd_backlight_mode` sysfs（`off` / `low` / `high` / `auto`），并在
     `Fn+F10` 切档时触发 `sysfs_notify()`，供用户态弹出准确文字 OSD。
4. **扩展接口**（位于 `/sys/bus/wmi/devices/B60BFB48-3E5B-49E4-A0E9-8CFFE1B3434B-4/`）：
   - `battery_soh`：电池健康度（%）
   - `charger_wattage`：PD 充电器实时协商瓦数（W）
   - `charger_high_power`：是否 ≥100W 充电器（`1`/`0`）
   - `performance_mode_raw`：读写原始 `0x0800` 模式码
   - `mic_mute_led`：硬件麦克风静音灯状态（`1`/`0`）
   - `kbd_backlight_mode`：键盘背光档位（`off` / `low` / `high` / `auto` / `unknown`）
5. **EV20 热键与状态同步 (`46C93E13-EE9B-4262-8488-563BCA757FEF`)**：
   - 接管事件 GUID，确保 `WMAA` 切换模式触发的 `_WED(0x20)` 正确执行 `NTDP()` 通知
     Intel DPTF；
   - `Fn+K`（`0x16`）切换模式时调用 `platform_profile_notify()`；
   - 右上角小米电脑管家专属键（`0x25` 按下 / `0x26` 松开）映射为 `KEY_PROG1`；
   - `Fn+F7` 小爱按键（`0x23` 按下 / `0x24` 松开，兼顾旧款 `0x1B`）映射为
     `KEY_SEARCH`；
   - `Fn+F8` Xiaomi Smart Hub 按键（`0x01`）映射为 `KEY_PROG2`；
   - `Fn+F10` 键盘背光（`0x05`：`0x00/0x05/0x0A/0x80`）同步更新
     `kbd_backlight_mode`；
   - 同时支持触控板开关（`0x06`）与麦克风静音键（`0x21`）。（`Fn+F9` 设置键走键盘
     标准组合键，不触发 WMI 事件。）

## 编译

```bash
cd adapters/drivers/xiaomi-xmcc-wmi
make                           # 或者 make KVER=<kernel-release>
```

需要内核头文件、gcc、make、kmod。内核升级后要重新编译。正常使用由仓库根目录的
`adapters/build-packages.sh --rebuild-drivers` 统一构建并打包，不需要单独手工安装。

## 通过适配器包使用

```bash
cd /path/to/xiaomibook-pc-manager-kde
bash adapters/build-packages.sh --rebuild-drivers
```

然后在 `mi-pc-manager` 的「适配」页导入
`adapters/release/xiaomi-tm2426-adapter-1.0.0.tar.gz`，再点击 **开启锁定**。helper 会：

1. 卸载原厂 `bitland_mifs_wmi` 和 `redmi_wmi`；
2. 加载 `xiaomi_xmcc_wmi`；
3. 等待 `charge_control_end_threshold` 等接口出现；
4. 任一步失败则回滚到原厂驱动。

锁定后：

- 重启电脑不会解除锁定，也不会恢复原厂驱动；锁定时 helper 会安装并启用
  `mi-pc-manager-lock.service`，开机时由它校验并加载本模块，**不需要应用开机自启**；
- 应用退出后模块继续保留；
- 只有点击“解除锁定”（或执行 helper 的 `unlock-adapter xiaomi-tm2426`）才会用
  `rmmod` 卸载本模块、恢复 `bitland_mifs_wmi` / `redmi_wmi` 并删除锁定状态；
  解锁还会停用并移除开机服务。

`rmmod` 是必要的：本模块由 `insmod` 直接从固定路径加载，不在当前内核的
`modules.dep` 中，因此 `modprobe -r xiaomi_xmcc_wmi` 找不到它。

## 开发时临时加载/回滚

```bash
make
make load       # 开发用；会尝试恢复 sparse-keymap/wmi 等依赖
make unload     # 恢复原厂 bitland_mifs_wmi / redmi_wmi
```

验证接口：

```bash
WMI=/sys/bus/wmi/devices/B60BFB48-3E5B-49E4-A0E9-8CFFE1B3434B-4
cat /sys/class/power_supply/BAT0/charge_control_end_threshold
cat /sys/class/power_supply/BAT0/charge_types
cat $WMI/battery_soh $WMI/charger_wattage $WMI/performance_mode_raw
cat /sys/class/platform-profile/platform-profile-0/profile
```

### 可选：DKMS 独立安装

本项目推荐使用适配器包，但驱动也可以独立用 DKMS 安装：

```bash
sudo mkdir -p /usr/src/xiaomi-xmcc-wmi-0.3.0
sudo cp xiaomi_xmcc_wmi.c Makefile dkms.conf /usr/src/xiaomi-xmcc-wmi-0.3.0/
sudo dkms add -m xiaomi-xmcc-wmi -v 0.3.0
sudo dkms build -m xiaomi-xmcc-wmi -v 0.3.0
sudo dkms install -m xiaomi-xmcc-wmi -v 0.3.0
```

DKMS 与 `mi-pc-manager` 的“锁定”是两套独立的加载方式；如果希望由应用管理并跨重启保持
锁定，请使用适配器包并不要在系统里同时启用冲突的 DKMS 自动加载。

## TM2426 内置键盘与 Caps Lock 指示灯

在 Linux 内核尚未合入 TM2426 的 `i8042` DMI quirk 前，内置键盘在默认参数下可能失灵。

- **推荐内核启动参数**：`i8042.nomux=1 i8042.noaux=1`
  - 触控板走 I2C（`GXTP7863`），不需要 PS/2 AUX/MUX；跳过 AUX/MUX 探测可让内置键盘
    正常工作，并保留 Caps Lock 物理指示灯（`/sys/class/leds/input*::capslock`）。
- **不推荐 `i8042.dumbkbd=1`**：它会禁用向键盘控制器写入的指令，导致 Caps Lock 物理
  指示灯永远无法点亮。

## 致谢

此驱动以及其 TM2307 衍生版本归属于 MangoGong 的
[`xiaomi-xmcc-wmi`](https://github.com/MangoGong/xiaomi-xmcc-wmi) 工作和 Linux 内核
`bitland-mifs-wmi` 上游生态，感谢原作者和贡献者。
