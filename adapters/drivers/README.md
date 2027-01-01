# 适配器驱动源码

这个目录保存两个机型的 Linux 内核模块源码，供 `adapters/build-packages.sh` 构建并打进
可导入的适配器压缩包。

| 目录 | 机型 | 模块名 | 驱动名 |
|---|---|---|---|
| [`xiaomi-mifs-wmi`](./xiaomi-mifs-wmi/) | XIAOMI / Redmi Book Pro 14 2024（TM2307） | `xiaomi_mifs_wmi` | `xiaomi-mifs-wmi` |
| [`xiaomi-xmcc-wmi`](./xiaomi-xmcc-wmi/) | REDMI Book Pro 14 2026（TM2426） | `xiaomi_xmcc_wmi` | `xiaomi-xmcc-wmi` |

## 构建

需要当前内核的头文件、`gcc`、`make` 和 `kmod`：

```bash
# Fedora
sudo dnf install "kernel-devel-$(uname -r)" gcc make kmod

# 只编译两个模块
make -C adapters/drivers/xiaomi-mifs-wmi
make -C adapters/drivers/xiaomi-xmcc-wmi

# 重新编译并生成可导入的适配器包
bash adapters/build-packages.sh --rebuild-drivers
```

内核升级后，旧模块的 `vermagic` 不再匹配，helper 会拒绝加载。请重启进新内核后重新编译
并生成适配器包。也可以在 `make` 时通过 `KVER=<release>` 指定目标内核。

## 在应用中使用

正常使用不需要直接 `insmod`：

1. 运行 `bash adapters/build-packages.sh --rebuild-drivers`；
2. 在 `mi-pc-manager` 的「适配」页导入 `adapters/release/xiaomi-tmXXXX-adapter-1.0.0.tar.gz`；
3. 点击“开启锁定”。helper 会校验 DMI、root 所有权、`vermagic`、Secure Boot 签名和
   模块名，然后卸载原厂 `bitland_mifs_wmi` / `redmi_wmi` 并加载适配器模块。

锁定时 helper 会安装并启用 `mi-pc-manager-lock.service`，重启不会解除锁定，也不会
恢复原厂驱动；只有点击“解除锁定”才会卸载适配器、恢复原厂驱动，并停用和移除该
开机服务。更多细节见各驱动目录的 README 和仓库根目录 README。

## 许可

这里的驱动源码和预编译模块是 **GPL-2.0-or-later**，以独立内核模块形式分发，详见各目录
的 `COPYING`。它们不是 MITNC 用户态应用的一部分，但会随适配器包一起被安装和加载。
用户态应用和适配器页面使用与参考项目相同的 MITNC-1.0，详见根目录 [LICENSE](../../LICENSE)。

## 致谢

两个驱动都离不开 [`MangoGong/mi-pc-manager-linux`](https://github.com/MangoGong/mi-pc-manager-linux)
和 [`MangoGong/xiaomi-xmcc-wmi`](https://github.com/MangoGong/xiaomi-xmcc-wmi) 的工作，
以及 Linux 内核 `bitland-mifs-wmi` 的上游作者和贡献者。
