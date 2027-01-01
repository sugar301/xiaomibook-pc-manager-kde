# 适配器与驱动

这是小米/红米笔记本硬件适配器的独立目录。应用本体只保留通用的 `generic` 适配器，
具体机型通过适配器包按需安装和加载。

## 目录

```text
adapters/
├── packages/              # 适配器包定义（清单、QML 页面、说明）
│   ├── xiaomi-tm2307/
│   └── xiaomi-tm2426/
├── drivers/               # 内核模块源码（GPL-2.0-or-later）
│   ├── xiaomi-mifs-wmi/   # TM2307
│   └── xiaomi-xmcc-wmi/   # TM2426
├── release/               # 可导入的压缩包、SHA256 和构建内核号
└── build-packages.sh
```

- `packages/` 和 `build-packages.sh` 属于用户态 MITNC 部分；
- `drivers/` 内的源码和编译出的模块属于 GPL-2.0-or-later，详见
  [`drivers/README.md`](./drivers/README.md)；
- `release/` 是构建产物，其中的包可以直接导入 `mi-pc-manager`。

## 适配器包格式

```text
xiaomi-tm2307-adapter-1.0.0.tar.gz
├── adapter.json
├── page.qml
├── README.md
└── driver/xiaomi-mifs-wmi.ko
```

`adapter.json` 声明：

- `id`、名称、DMI 匹配规则和目标能力；
- 是否需要内核驱动；
- 驱动名和模块名；
- 需要卸载的原厂模块；
- 加载成功后必须出现的 `/sys` 探测路径。

`page.qml` 是该机型在「适配」页里的界面和开关。它运行在普通用户权限下，只能通过应用
提供的通用 `backend` API 操作设备，内核模块由提权 helper 校验和加载。

## 构建

```bash
# Fedora：内核头文件
sudo dnf install "kernel-devel-$(uname -r)" gcc make kmod

# 编译两个内核模块并生成压缩包
bash adapters/build-packages.sh --rebuild-drivers
```

生成结果：

```text
adapters/release/xiaomi-tm2307-adapter-1.0.0.tar.gz
adapters/release/xiaomi-tm2426-adapter-1.0.0.tar.gz
adapters/release/SHA256SUMS
adapters/release/KERNEL
```

`KERNEL` 记录生成时使用的内核版本；驱动与内核实现在启动时通过 `vermagic` 校验。
内核升级后需要重新运行脚本，不能继续使用旧包。

## 当前适配器

| 适配器 ID | 机型 | 驱动模块 | 模块名 | 说明 |
|---|---|---|---|---|
| `xiaomi-tm2307` | XIAOMI / Redmi Book Pro 14 2024 | `xiaomi-mifs-wmi` | `xiaomi_mifs_wmi` | 固定 80% 充电保护、SOH、适配器高功率、原始性能码、麦克风灯、键盘背光状态 |
| `xiaomi-tm2426` | REDMI Book Pro 14 2026 | `xiaomi-xmcc-wmi` | `xiaomi_xmcc_wmi` | 40–100% 七档充电、SOH、PD 瓦数、麦克风灯、键盘背光状态 |

TM2307 是当前维护者实机验证过的平台；TM2426 驱动与打包链路已提供，但需要对应硬件
验证。TM2426 在某些内核上可能需要 `i8042.nomux=1 i8042.noaux=1`，详见驱动 README。

## 导入与锁定

```bash
# 由应用导入（会弹管理员授权）
mi-pc-manager
# 或在终端导入
sudo /usr/libexec/mi-pc-manager-helper install-adapter \
  "$PWD/adapters/release/xiaomi-tm2307-adapter-1.0.0.tar.gz"
```

导入只把页面和模块安装到 root 所有的固定目录，**不会加载内核模块**。之后在「适配」页
点击“开启锁定”才会加载。

- 重启电脑不会解除锁定，也不会恢复原厂驱动；锁定期间
  `mi-pc-manager-lock.service` 会在开机时重新校验并加载驱动，应用不需要开机自启；
- 只有点击“解除锁定”才会卸载适配器、恢复原厂驱动并删除锁定状态。解锁成功时 helper
  还会停用并删除 `/etc/systemd/system/mi-pc-manager-lock.service`，未锁定时系统中
  不存在这个开机服务；
- 模块通过 `insmod` 从固定路径加载，解除时必须用 `rmmod`。它不在当前内核的
  `modules.dep` 中，`modprobe -r` 找不到它。

## License

- `adapter.json`、`page.qml`、本目录的脚本和文档：`LicenseRef-MITNC-1.0`；
- `drivers/` 中的内核驱动源码与编译模块：`GPL-2.0-or-later`；
- 参考项目与驱动来源见仓库根目录 [README](../README.md) 和 [`drivers/README.md`](./drivers/README.md)。
