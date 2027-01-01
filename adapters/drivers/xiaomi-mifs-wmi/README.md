# xiaomi-mifs-wmi（TM2307 版）

面向 **XIAOMI / Redmi Book Pro 14 2024（主板 TM2307）** 的 out-of-tree MIFS WMI 驱动。
接口形式参考 [`xiaomi-xmcc-wmi`](https://github.com/MangoGong/xiaomi-xmcc-wmi)（TM2426），
但只使用 TM2307 固件实际实现的 WMAA 命令。

- 许可证：**GPL-2.0-or-later**（详见 `COPYING`）
- 模块名：`xiaomi_mifs_wmi`
- 文件：`xiaomi-mifs-wmi.ko`
- DMI 限制：`XIAOMI` + `board_name = TM2307`；其他机型会拒绝加载

## TM2307 固件能力（已核对 ACPI / 内核邮件列表）

| WMI 命令 | 功能 | 本驱动接口 |
|---|---|---|
| `0x08` GET/SET | 性能档位：1 均衡、2 安静、3 性能、4 满速 | `platform_profile`（low-power / balanced / performance / max-power）、`performance_mode_raw` |
| `0x0a/5` GET/SET | 麦克风静音（MIUT） | `xiaomi::micmute` LED（`audio-micmute` trigger）、`mic_mute_led`、`KEY_MICMUTE` |
| `0x10/1` GET | 电池健康度 SOH1 | `battery_soh` |
| `0x10/2` GET/SET | 充电保护 LONL（固定 80%） | `charge_types`（Standard / Long Life） |
| `0x10/3` GET | 适配器是否低于高功率阈值（TM2307 为 100W） | `charger_high_power` |
| 事件 `0x05` | Fn+F10 键盘背光档位 | `kbd_backlight_mode`（只读） |

**没有实现、因此不暴露的接口：**

- 40 / 50 / 60 / 70 / 90% 充电阈值（TM2307 的 `0x10/2` 只有开/关 80%）；
- `charge_control_end_threshold`；
- `charger_wattage`（`0x10/6` 未实现）；
- 键盘背光亮度写入（`0x12` 未实现）；
- 风扇转速/温度（`0x0d`/`0x16` 未实现）、GPU 模式等。

## 编译

```bash
cd adapters/drivers/xiaomi-mifs-wmi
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
`adapters/release/xiaomi-tm2307-adapter-1.0.0.tar.gz`，再点击 **开启锁定**。helper 会：

1. 卸载原厂 `bitland_mifs_wmi` 和 `redmi_wmi`；
2. 加载 `xiaomi_mifs_wmi`；
3. 等待 `charge_types`、`battery_soh` 等接口出现；
4. 任一步失败则回滚到原厂驱动。

锁定后：

- 重启电脑不会解除锁定，也不会恢复原厂驱动；锁定时 helper 会安装并启用
  `mi-pc-manager-lock.service`，开机时由它校验并加载本模块，**不需要应用开机自启**；
- 应用退出后模块继续保留；
- 只有点击“解除锁定”（或执行 helper 的 `unlock-adapter xiaomi-tm2307`）才会用
  `rmmod` 卸载本模块、恢复 `bitland_mifs_wmi` / `redmi_wmi` 并删除锁定状态；
  解锁还会停用并移除开机服务。

`rmmod` 是必要的：本模块由 `insmod` 直接从固定路径加载，不在当前内核的
`modules.dep` 中，因此 `modprobe -r xiaomi_mifs_wmi` 找不到它。

## 手动测试/回滚

不推荐日常手动 `insmod`，仅在开发调试时使用：

```bash
sudo modprobe -r bitland_mifs_wmi redmi_wmi 2>/dev/null || true
sudo modprobe sparse-keymap wmi
sudo insmod ./xiaomi-mifs-wmi.ko

# 回滚到原厂
sudo rmmod xiaomi_mifs_wmi
sudo modprobe bitland_mifs_wmi redmi_wmi
```

加载后接口位置：

- `/sys/class/platform-profile/platform-profile-0/{choices,profile}`
- `/sys/class/power_supply/BAT0/{charge_types,charge_type}`
- `/sys/class/leds/xiaomi::micmute/`
- `/sys/bus/wmi/devices/B60BFB48-3E5B-49E4-A0E9-8CFFE1B3434B-4/{battery_soh,charger_high_power,performance_mode_raw,mic_mute_led,kbd_backlight_mode}`

## 注意

- 0 不是有效的风扇档位；驱动在探测时若读到 0 会写回 1（balanced）。
- 锁定后 PPD 的“性能”对应 QFAN 3（Turbo），`max-power` 对应 QFAN 4（满速，需要显式选择）。
- SOH1 来自 EC，可能和 `energy_full / energy_full_design` 不一致；后者是电池容量估算。
- 本模块接管原厂 `bitland_mifs_wmi` 和 `redmi_wmi` 的两条 WMI 设备流。
- 事件处理采用上游合并后的 Redmi/bitland 键位映射（Open App → `KEY_PROG1`、
  计算器/浏览器/截屏、Fn 键、麦克风静音 → `KEY_MICMUTE`、AI → `KEY_ASSISTANT`）；
  `kbd_backlight_mode` 由 Fn+F10 事件实时更新。
- Secure Boot 开启时需要签名模块；未签名模块会被 helper 拒绝加载。

## 致谢

此驱动改编自 MangoGong 的 `xiaomi-xmcc-wmi`，并参考了上游 `bitland-mifs-wmi` 的
WMI 事件处理和键位映射。感谢原作者和 Linux 内核社区的贡献。
