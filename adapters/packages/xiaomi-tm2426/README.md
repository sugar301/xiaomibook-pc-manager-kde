# Xiaomi XMCC（TM2426）适配器包

面向 **REDMI Book Pro 14 2026 / 主板 TM2426** 的适配器包。应用本体不包含这个机型的
适配器定义；能力、页面、功能开关和驱动都由适配器包提供。

## 内容

| 文件 | 说明 |
|---|---|
| `adapter.json` | 适配器 ID、DMI 匹配、能力、驱动模块名、原厂驱动和探测接口 |
| `page.qml` | 适配器页面：状态、SOH、PD 瓦数、七档充电上限、性能模式、麦克风与键盘背光 |
| `driver/xiaomi_xmcc_wmi.ko` | 内核模块，模块名 `xiaomi_xmcc_wmi`，驱动名 `xiaomi-xmcc-wmi` |

内核模块由 `adapters/build-packages.sh` 按打包时的内核编译。`vermagic` 与目标内核不一致时
helper 会拒绝加载。Secure Boot 开启时还需要给模块签名；当前模块未签名。

## 安装与锁定

在应用「适配」页使用 **导入适配器包** 选择本压缩包，或执行：

```bash
sudo /usr/libexec/mi-pc-manager-helper install-adapter \
  "/path/to/xiaomi-tm2426-adapter-1.0.0.tar.gz"
```

导入后模块只是安装到 root 所有的固定位置，**不会加载**。再在「适配」页点击
**开启锁定**，helper 会先卸载 `bitland_mifs_wmi` 和 `redmi_wmi`，再加载本模块并等待
`charge_control_end_threshold` 等接口出现。

锁定后：

- 适配器 ID 写入 `/var/lib/mi-pc-manager/locked-adapter`；
- 应用退出后模块继续保留；
- 重启电脑不会解除锁定，也不会恢复原厂驱动；锁定时 helper 会安装并启用
  `mi-pc-manager-lock.service`，开机时由它校验并加载本模块，**不需要应用开机自启**；
- 只有点击“解除锁定”才会卸载本模块、恢复 `bitland_mifs_wmi` / `redmi_wmi` 并删除
  锁定状态；解锁还会停用并移除开机服务，之后开机不再加载本适配器。

状态文件在开机时若校验失败，helper 会回滚原厂驱动；可以用
`journalctl -u mi-pc-manager-lock.service` 查看。

## 页面提供的控制

- 40 / 50 / 60 / 70 / 80 / 90 / 100% 七档充电上限；
- 标准性能模式切换（通过 PowerProfiles，Fn+K 切换时驱动会同步平台档位）；
- 麦克风静音（PipeWire，硬件 `xiaomi::micmute` LED 自动联动）；
- SOH、PD 充电器瓦数、原始性能码和 Fn+F10 键盘背光的只读显示。

## 已知事项

- TM2426 在 Linux 键盘驱动尚未包含相应 i8042 quirk 时，可能需要内核参数
  `i8042.nomux=1 i8042.noaux=1`，否则内置键盘可能无法工作；不要使用
  `i8042.dumbkbd=1`，它会关闭 Caps Lock 物理指示灯。
- 当前包按 TM2426 的 DMI 匹配；在 TM2307 上导入会被标记为“不兼容当前机型”，
  helper 也会拒绝锁定。

## 许可

- `adapter.json`、`page.qml` 和本说明：`LicenseRef-MITNC-1.0`；
- `driver/xiaomi_xmcc_wmi.ko`：GPL-2.0-or-later（独立内核模块）。

驱动源码与 GPL-2.0-or-later 许可证位于仓库的
[`adapters/drivers/xiaomi-xmcc-wmi/`](https://github.com/sugar301/xiaomibook-pc-manager-kde/tree/main/adapters/drivers/xiaomi-xmcc-wmi)。
