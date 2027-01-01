# AGENTS.md — XiaomiBook PC Manager KDE

## Repository Scope & Licensing

This repository is a derivative of
[MangoGong/mi-pc-manager-linux](https://github.com/MangoGong/mi-pc-manager-linux).

- The userspace application (`src/`, `helper/`, `packaging/`, `adapters/packages/`) is
  licensed under **MIT + NO CLAUDE License (`MITNC-1.0`)**, SPDX
  `LicenseRef-MITNC-1.0`. Every new userspace source/script file must carry that header.
- Kernel drivers under `adapters/drivers/` are **GPL-2.0-or-later** and are separate
  kernel modules. Do not copy GPL driver code into userspace files, and do not relicense
  driver sources as MITNC. `adapters/drivers/` is the only allowed location for kernel
  module source code.
- The userspace application must remain decoupled from a single driver implementation.
  Model IDs, driver names, stock module names, probe paths and capability lists belong in
  `adapters/packages/*/adapter.json`, never in application C++/QML. The application has
  only the built-in `generic` fallback adapter.
- The reference project is credited in `README.md` and `NOTICE`; preserve those notices.

## Architecture & Interfaces

- **Tech stack**: Qt6 C++17 / QML (`qmake6`, `Qt6Core`, `Qt6Gui`, `Qt6Widgets`,
  `Qt6Qml`, `Qt6Quick`, `Qt6QuickControls2`, `Qt6DBus`, optional `LayerShellQt`),
  targeting KDE Plasma 6 Wayland while remaining usable on other desktops.
- **Unprivileged GUI**: the GUI process (`mi-pc-manager`) must always run as the normal user.
  - Performance profiles: read/write via D-Bus (`org.freedesktop.UPower.PowerProfiles` /
    `net.hadess.PowerProfiles`), never root.
  - Microphone mute: read/write via PipeWire `wpctl @DEFAULT_AUDIO_SOURCE@` (kernel
    `audio-micmute` LED trigger handles the hardware LED), never root.
  - Display refresh rate: read/write via `kscreen-doctor`, never root.
  - Single-instance hotkey toggle: session D-Bus service
    `io.github.mangogong.MiPcManager` (`/MainWindow`, `--toggle` / `--quick` /
    `--minimized`). The upstream identifiers are retained for compatibility.
- **Privileged writes**: ONLY through `pkexec` invoking
  `helper/mi-pc-manager-helper` with strict command and value validation. Adapter metadata
  is read through `mi-pc-manager-package`; there is no hardcoded adapter-id or module
  whitelist. Never pass arbitrary paths, module names or shell snippets to `pkexec`.
- **Adapter packages**: installed root-owned under `/usr/lib/mi-pc-manager/adapters/<id>/`
  with `adapter.json`, `page.qml` and optional `README.md`; the optional module lives at
  `/usr/lib/mi-pc-manager/modules/<id>.ko`. The package `page.qml` is loaded with a QML
  `Loader`, must declare `property var theme`, and may use only the generic `backend`
  API plus standard Qt modules. Package installation never loads the module.
- **On-demand kernel control**: the GUI starts without loading kernel modules and only
  injects the selected adapter after an explicit user action. Before `insmod` the helper
  validates package metadata, DMI, root ownership, path chain, `vermagic`, Secure Boot
  signature and actual module name. Failures must roll back the stock driver.
- **Unloading**: adapters are loaded with `insmod` from the fixed path and are not in
  `/lib/modules/$(uname -r)/modules.dep`. Unload them with `rmmod` (with `modprobe -r`
  only as a fallback); `modprobe -r` alone fails with "Module not found" and leaves the
  adapter locked.
- **Persistent lock and service lifecycle**: an explicit lock writes the adapter id to
  `/var/lib/mi-pc-manager/locked-adapter` and then installs/enables
  `/etc/systemd/system/mi-pc-manager-lock.service` from the package template at
  `/usr/lib/mi-pc-manager/mi-pc-manager-lock.service`. The service runs
  `mi-pc-manager-helper boot-lock` at boot. Reboot does not unlock and does not restore
  stock drivers. Explicit unlock removes the state, disables the service, and removes the
  unit file from `/etc/systemd/system`; no boot check may remain while unlocked. The GUI
  must not inject drivers at startup. If service setup fails during locking, roll back the
  adapter and stock modules.
- **SELinux module loading**: the boot service runs as `unconfined_service_t`. Fedora's
  targeted policy lets that domain load `modules_object_t` (via `can_load_kernmodule`)
  while `secure_mode_insmod` is off, but denies `lib_t`. Keep
  `/usr/lib/mi-pc-manager/modules/` labeled `modules_object_t` through the file-context
  policy module in `selinux/`; do not add broad `module_load` allow rules. The RPM
  `%post` must load the policy and run `restorecon`; adapter writes inherit the directory
  label. Verify failed boots with `journalctl -u mi-pc-manager-lock.service` and
  `ausearch -m avc`.
- **External desktop tools**: long-lived helper apps (system monitor, calculator, editor,
  screenshot, etc.) must be launched through a separate `systemd-run --user` transient
  unit, never as direct children of the GUI. A direct child inherits the KDE
  `app-mi-pc-manager@...service` cgroup and keeps that app unit alive after the GUI exits.
- **Optional driver sysfs** (read-only degradation when missing):
  - `/sys/class/power_supply/BAT*/charge_control_end_threshold` & `charge_types`
  - `/sys/class/leds/xiaomi::micmute/brightness`
  - `/sys/bus/wmi/devices/B60BFB48-3E5B-49E4-A0E9-8CFFE1B3434B-4/{battery_soh,charger_wattage,charger_high_power,performance_mode_raw}`

## Build & Verification

```bash
# Adapter packages (kernel driver build requires matching kernel headers)
sudo dnf install "kernel-devel-$(uname -r)" gcc make kmod
bash adapters/build-packages.sh --rebuild-drivers

qmake6 mi-pc-manager.pro
make -j$(nproc)
timeout 3 dbus-run-session -- env \
  MIPC_DEV_ADAPTER_DIR="$PWD/adapters/packages" \
  QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./mi-pc-manager

bash -n helper/mi-pc-manager-helper packaging/install-local.sh \
        packaging/bind-kde-hotkey.sh adapters/build-packages.sh
python3 -m py_compile helper/mi-pc-manager-package
```

Never commit qmake/module build artifacts or `dist/`. `adapters/release/` is an intentional
tracked deliverable containing generated adapter archives, `SHA256SUMS` and `KERNEL`.
Do not edit generated files there by hand; rerun `adapters/build-packages.sh`.
See `packaging/rpm/mi-pc-manager.spec` for the generic RPM; it must not bundle adapter
packages or kernel modules.
