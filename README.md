# XiaomiBook PC Manager KDE

**小米 / 红米笔记本的 Qt6 + KDE Plasma 原生硬件与电源控制中心。**

仓库地址：<https://github.com/sugar301/xiaomibook-pc-manager-kde>

本项目基于 [MangoGong / mi-pc-manager-linux](https://github.com/MangoGong/mi-pc-manager-linux)
二次开发，保留其无边框主控台、LayerShellQt 快捷面板、PowerProfiles / PipeWire /
kscreen 集成和桌面工具入口，并在此基础上增加了**可导入的硬件适配器包、按需内核驱动、
跨重启锁定和 Fedora RPM 打包**。

> 当前 RPM 版本：`0.4.0-fc45`。实机主要验证环境：Redmi Book Pro 14 2024（TM2307）、
> Fedora 45、Linux `7.3.11-300.fc45.x86_64`、KDE Plasma 6 Wayland。
> TM2426 驱动和适配器包已提供，但需要 REDMI Book Pro 14 2026 真机验证。

![适配器页面](./docs/adapters-page.png)

## 和参考项目的区别

参考项目把主要的电池、性能和硬件逻辑直接放在 Qt 应用里，并通过外部内核驱动配合使用。
本项目对这一点做了结构性改造：

| 方向 | [MangoGong/mi-pc-manager-linux](https://github.com/MangoGong/mi-pc-manager-linux) | 本项目 |
|---|---|---|
| 硬件适配 | 应用内置固定逻辑 | 适配器包独立安装；应用只内置 `generic` 回退适配器 |
| 页面和开关 | 随应用发布 | 每个适配器的 `page.qml` 和清单随包发布，更新适配器不必重编应用 |
| 设备识别 | 代码内固定 | 适配器清单声明 DMI、能力、驱动模块名、原厂模块和探测路径 |
| 内核驱动 | 外部驱动，手动处理 | helper 校验 DMI、模块名、root 所有权、目录链、`vermagic` 和 Secure Boot 签名后按需加载 |
| 驱动加载失败 | 取决于手动操作 | 自动卸载新模块并回滚原厂驱动 |
| 重启行为 | 未提供锁定状态恢复 | 锁定时才安装并启用 systemd 服务，重启后仍加载适配器驱动；解锁后移除服务 |
| 解除锁定 | 没有统一流程 | 先恢复充电上限，再用 `rmmod` 卸载适配器，最后恢复原厂驱动并停止下次开机加载 |
| 分发方式 | Arch `PKGBUILD` | Fedora RPM（应用本体）、Arch `PKGBUILD`、本地安装脚本和独立适配器压缩包 |
| 适配硬件 | 侧重 TM2426 / 7 档充电 | TM2307 与 TM2426 各自独立适配；TM2307 按固件实际能力裁剪为 80% / 100% |
| 外部工具启动 | 由应用直接拉起 | 通过独立 systemd user unit 启动，不把系统监视器等进程留在应用的 `app-*` cgroup |
| 界面修复 | — | 适配器页、左侧窗口圆角、概览页麦克风切换和重启提示澄清 |

保留了参考项目已有的：

- 无边框主控台与快捷控制浮层；
- LayerShellQt Wayland 定位；
- 性能模式、刷新率、麦克风静音、桌面工具和诊断信息；
- 普通用户运行，只有明确授权后才进行特权硬件操作。

## 目录

```text
.
├── src/                    # Qt6 C++ / QML 应用
├── helper/                 # 提权 helper、适配器包安装工具、Polkit 策略
├── packaging/              # desktop 文件、systemd、install-local、PKGBUILD、RPM spec
├── selinux/                # 开机服务加载模块所需的 SELinux 文件上下文
├── adapters/
│   ├── packages/           # 适配器包定义：adapter.json + page.qml
│   ├── drivers/            # 两个内核模块源码（GPL-2.0-or-later）
│   ├── release/            # 可直接导入的适配器压缩包、SHA256、构建内核号
│   └── build-packages.sh
├── docs/                   # README 使用的截图
├── LICENSE                 # MITNC-1.0，与参考项目相同
├── NOTICE                  # 参考项目和上游驱动的版权与来源说明
└── mi-pc-manager.pro
```

## 核心功能

- **适配器包导入**：在「适配」页导入 `.tar.gz`；带驱动时由 `pkexec` 安装到 root 所有的
  `/usr/lib/mi-pc-manager/adapters/<id>/` 和 `/usr/lib/mi-pc-manager/modules/<id>.ko`。
- **按需内核控制**：应用启动时不加载任何内核模块；只有点击“开启锁定”才加载驱动。
  加载失败自动回滚原厂 `bitland_mifs_wmi` / `redmi_wmi`。
- **跨重启锁定（按需开机服务）**：锁定写入 `/var/lib/mi-pc-manager/locked-adapter`。
  只有锁定时，helper 才把 `mi-pc-manager-lock.service` 安装到
  `/etc/systemd/system` 并启用；重启时由它校验并加载驱动。
  **重启电脑不会解除锁定，也不会恢复原厂驱动；只有点击“解除锁定”才会恢复原厂驱动，
  并禁用、删除该服务。**应用不需要开机自启。
- **解除锁定**：恢复充电上限，用 `rmmod` 卸载通过 `insmod` 加载的适配器，再恢复原厂
  驱动并删除锁定状态。
- **机型专属页面**：适配器的页面、能力展示和功能开关全部在包的 `page.qml` 中；
  应用侧只提供通用 `backend` API。
- **两套现成适配器**：TM2307 使用 `xiaomi-mifs-wmi`，TM2426 使用 `xiaomi-xmcc-wmi`，
  驱动源码和 GPL 许可证都在 `adapters/drivers/`。

## 快速开始（Fedora）

安装构建依赖并构建应用和适配器：

```bash
# Qt、内核头文件和打包基础依赖
sudo dnf install qt6-qtbase-devel qt6-qtdeclarative-devel \
    checkpolicy policycoreutils \
    layer-shell-qt-devel polkit python3 kmod procps-ng \
    gcc make "kernel-devel-$(uname -r)"

# 编译两个内核模块并生成适配器包
bash adapters/build-packages.sh --rebuild-drivers

# 编译应用
qmake6 mi-pc-manager.pro
make -j"$(nproc)"

# 安装 helper、Polkit 策略、systemd 服务模板、SELinux 策略和 root 目录（不会加载模块）
sudo bash packaging/install-local.sh

./mi-pc-manager
```

启动后进入「适配」页，点击 **导入适配器包**，选择：

```text
adapters/release/xiaomi-tm2307-adapter-1.0.0.tar.gz
```

选中适配器后再点击 **开启锁定**。TM2426 包留给对应机型的机器使用。

### Fedora RPM

```bash
sudo dnf install rpm-build rpmdevtools \
    checkpolicy policycoreutils \
    qt6-qtbase-devel qt6-qtdeclarative-devel layer-shell-qt-devel
bash packaging/rpm/build-rpm.sh
# 如果之前安装过同版本或旧版，先卸载，再安装新包
sudo dnf remove mi-pc-manager
sudo dnf install ./dist/mi-pc-manager-0.4.0-fc45.x86_64.rpm
```

新包显示版本为 `0.4.0-fc45`，没有 Epoch。因为 RPM 会把 `fc45` 判定为比旧包的数字
release `3` / `4` 更旧，而且同版本 RPM 也不能直接升级，已安装同版本或旧版时需要先
卸载再安装。RPM 的 `Packager`、`Vendor` 以及 AppStream 元数据里的开发者均显示为
`sugar301`，RPM 描述中包含仓库地址。

RPM **只包含应用本体、helper、Polkit 策略、AppStream 元数据、SELinux 文件上下文策略和 systemd 服务模板，不包含适配器或内核模块**。
安装后从「适配」页导入 `adapters/release/*.tar.gz` 即可。

### Arch Linux

仓库内提供 [`packaging/PKGBUILD`](./packaging/PKGBUILD)，`source` 指向本仓库：

```bash
cd packaging
makepkg -si
```

如果系统启用了 SELinux，并且装有 `checkpolicy` 和 `policycoreutils`，PKGBUILD 会一并
编译和安装同一份文件上下文策略；没有这些工具时不会强行依赖，普通 Arch 构建仍可继续。

## 适配器包与驱动

当前 `adapters/release/` 中的两个包由 `adapters/build-packages.sh` 生成，记录在
`adapters/release/KERNEL`。驱动与目标内核绑定，内核升级后请重新生成：

```bash
bash adapters/build-packages.sh --rebuild-drivers
```

适配器包格式：

```text
xiaomi-tm2307-adapter-1.0.0.tar.gz
├── adapter.json      # DMI、能力、模块名、原厂模块、probe 路径
├── page.qml          # 机型页面和功能开关
├── README.md
└── driver/
    └── xiaomi-mifs-wmi.ko
```

当前适配器：

| 包 | 机型 | 驱动 | 模块名 | 主要接口 |
|---|---|---|---|---|
| `xiaomi-tm2307` | XIAOMI / Redmi Book Pro 14 2024 | `xiaomi-mifs-wmi` | `xiaomi_mifs_wmi` | 80/100% 充电、SOH、适配器高功率、原始性能码、麦克风灯、背光状态 |
| `xiaomi-tm2426` | REDMI Book Pro 14 2026 | `xiaomi-xmcc-wmi` | `xiaomi_xmcc_wmi` | 40–100% 七档充电、SOH、PD 瓦数、麦克风灯、背光状态 |

驱动源码和构建说明见 [`adapters/drivers/README.md`](./adapters/drivers/README.md)，
包定义和导入步骤见 [`adapters/README.md`](./adapters/README.md)。

## 锁定、重启与解除

1. 点击 **开启锁定** 并由 `pkexec` 授权后，helper 加载驱动、写入锁定文件，然后才把
   `/usr/lib/mi-pc-manager/mi-pc-manager-lock.service` 安装到
   `/etc/systemd/system` 并启用。
2. **重启电脑不会解除锁定**；systemd 会读取锁定文件、重新校验并加载该驱动，不需要在
   重启后先打开应用，也不需要把应用设为开机自启。
3. 只有点击 **解除锁定**，或执行：

   ```bash
   sudo /usr/libexec/mi-pc-manager-helper unlock-adapter xiaomi-tm2307
   ```

   才会卸载适配器驱动、恢复 `bitland_mifs_wmi` / `redmi_wmi`、删除锁定文件，并停用和
   删除 `/etc/systemd/system/mi-pc-manager-lock.service`。解锁后系统中不再有这个
   开机服务，之后开机也不会再检查或加载适配器。

> 适配器模块是通过 `insmod` 从固定路径加载的，不在当前内核的 `modules.dep` 中。
> 因此解除锁定必须优先用 `rmmod`；仅执行 `modprobe -r xiaomi_mifs_wmi` 会报
> `Module not found`，无法触发解除流程。

### SELinux

Fedora 的 targeted 策略下，systemd 开机服务运行在 `unconfined_service_t`，该域默认
不能加载标为 `lib_t` 的文件；直接加载 `/usr/lib/mi-pc-manager/modules/` 下的模块会得到
`module_load` 拒绝。RPM 会安装一个只提供文件上下文的 SELinux 策略模块，把该目录标成
`modules_object_t`，开机服务就能像加载普通内核模块一样加载适配器。策略没有添加全局
`module_load` 允许规则，也没有修改 `secure_mode_insmod` 布尔值。可以用
`getsebool secure_mode_insmod` 检查；该布尔值为 `on` 时开机服务仍可能被拒绝，本包不会
自动修改它。

如果手动安装或升级后仍然看到 SELinux 拒绝，可执行：

```bash
sudo semodule -i /usr/share/selinux/packages/targeted/mi-pc-manager.pp
sudo restorecon -RF /usr/lib/mi-pc-manager/modules
sudo ausearch -m avc -ts recent
```

查看该文件上下文是否为 `modules_object_t`：

```bash
ls -Z /usr/lib/mi-pc-manager/modules/
```

### 内核升级

内核更新后，旧 `.ko` 的 `vermagic` 不再匹配，helper 会拒绝加载并让系统继续使用原厂
驱动。请在新内核启动后执行：

```bash
sudo dnf install "kernel-devel-$(uname -r)"
bash adapters/build-packages.sh --rebuild-drivers
sudo /usr/libexec/mi-pc-manager-helper unlock-adapter xiaomi-tm2307  # 清除旧锁定
sudo /usr/libexec/mi-pc-manager-helper install-adapter \
  "$PWD/adapters/release/xiaomi-tm2307-adapter-1.0.0.tar.gz"
```

然后打开应用重新点击“开启锁定”。导入前必须先清除旧的锁定状态，否则包工具会拒绝
覆盖当前适配器。

## 开发与验证

```bash
bash -n helper/mi-pc-manager-helper \
        packaging/install-local.sh \
        adapters/build-packages.sh
python3 -m py_compile helper/mi-pc-manager-package

# 使用开发目录只预览 UI，不触碰内核
MIPC_DEV_ADAPTER_DIR="$PWD/adapters/packages" \
  timeout 3 env QT_QPA_PLATFORM=offscreen ./mi-pc-manager
```

更细的适配器格式、驱动能力和锁定流程见
[`adapters/README.md`](./adapters/README.md) 和
[`adapters/drivers/`](./adapters/drivers/README.md)。

## 注意事项

- TM2307 是当前维护者实机验证的平台（Fedora 45 / 内核 7.3.11 / KDE Plasma 6）；
  TM2426 的驱动和适配器包已提供，但仍需对应真机验证。
- 驱动目前未签名。Secure Boot 开启时 helper 会拒绝加载未签名模块，需要先给模块签名。
- 为兼容已安装版本和上游配置，程序名、桌面文件以及 D-Bus / Polkit 标识仍沿用
  `mi-pc-manager` 和 `io.github.mangogong.*`；它们不影响本项目独立演进。
- 从应用里启动的系统监视器、计算器、记事本、截屏等桌面工具使用独立的 systemd user
  unit，不再继承 KDE 的 `app-mi-pc-manager@...service` cgroup；关闭应用后，`app-*`
  单元不会被这些工具拖住。
- 本项目是非官方社区项目，与小米公司没有隶属关系。

## 参与

欢迎提交 Issue 和 Pull Request；涉及硬件问题时请附上机型、内核版本、`dmesg` 和
`journalctl -u mi-pc-manager-lock.service` 的相关日志。

## 致谢

- 特别感谢 **[MangoGong](https://github.com/MangoGong)** 及
  [`mi-pc-manager-linux`](https://github.com/MangoGong/mi-pc-manager-linux)：
  本项目的 Qt/QML 界面、KDE 集成和最初的硬件控制架构来自该项目。
- 感谢 [`xiaomi-xmcc-wmi`](https://github.com/MangoGong/xiaomi-xmcc-wmi)
  的 ACPI 分析、内核接口设计和热键处理；TM2307 驱动由该项目改编。
- 感谢 Linux 内核 [`bitland-mifs-wmi`](https://github.com/torvalds/linux)
  生态的作者和贡献者，以及 Qt / KDE / Fedora 社区的公开工作。

## License

用户态应用、helper、适配器包定义和文档使用 **MIT + No Claude License
(MITNC-1.0)**，与参考项目 [MangoGong/mi-pc-manager-linux](https://github.com/MangoGong/mi-pc-manager-linux)
相同，详见 [LICENSE](./LICENSE) 与 [NOTICE](./NOTICE)。
原项目版权归 MangoGong 所有；本项目的修改、适配器包支持、打包和文档修改
版权归 sugar301 所有。

`adapters/drivers/` 下的内核驱动源码和相应预编译模块使用
**GPL-2.0-or-later**，详见各驱动目录的 `COPYING`。这些驱动是独立内核模块，不属于
MITNC 用户态应用。

内置 Material Icons 字体来自 Google Material Design Icons，使用 **Apache-2.0**。

AppStream 元数据 `packaging/mi-pc-manager.metainfo.xml` 使用 **CC0-1.0**。
