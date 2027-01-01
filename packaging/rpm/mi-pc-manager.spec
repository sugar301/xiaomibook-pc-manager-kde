# SPDX-License-Identifier: LicenseRef-MITNC-1.0
%global debug_package %{nil}

Name:           mi-pc-manager
Version:        0.4.0
Release:        fc45
Summary:        Native Qt6 hardware and power control center for Xiaomi / RedmiBook
License:        LicenseRef-MITNC-1.0 AND Apache-2.0 AND CC0-1.0
URL:            https://github.com/sugar301/xiaomibook-pc-manager-kde
Packager:       sugar301 <https://github.com/sugar301>
Vendor:         sugar301
Source0:        %{name}-%{version}.tar.gz
BuildArch:      x86_64
ExclusiveArch:  x86_64

BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  layer-shell-qt-devel
BuildRequires:  desktop-file-utils
BuildRequires:  checkpolicy
BuildRequires:  policycoreutils

Requires:       python3
Requires:       kmod
Requires:       polkit
Requires:       bash
Requires:       procps-ng
Requires:       systemd
Requires:       qt6-qtbase
Requires:       qt6-qtdeclarative
Requires:       layer-shell-qt
Requires(post):  systemd
Requires(preun): systemd
Requires(postun): systemd
Requires(post):  policycoreutils
Requires(preun): policycoreutils

Recommends:     power-profiles-daemon
Recommends:     wireplumber
Recommends:     libkscreen

%description
Mi PC Manager for Linux is a lightweight Qt6/QML hardware and power control
center for Xiaomi and RedmiBook laptops on KDE Plasma / Wayland.

This package contains the generic application, its narrow privileged helper,
the Polkit policy, the boot-load service template and the SELinux file-context
policy needed by the boot service. The service is installed only while an
adapter is locked. Hardware adapters (including their QML pages and kernel
drivers) are deliberately NOT bundled:
they are distributed as separate adapter archives and imported from the
application's Adapter page. The application starts without loading any kernel
module.

GitHub:
https://github.com/sugar301/xiaomibook-pc-manager-kde

%prep
%autosetup -n %{name}-%{version}

%build
qmake6 mi-pc-manager.pro
%make_build
checkmodule -M -m -o mi_pc_manager.mod selinux/mi_pc_manager.te
semodule_package -o mi_pc_manager.pp -m mi_pc_manager.mod \
    -f selinux/mi_pc_manager.fc

%install
install -Dpm0755 mi-pc-manager %{buildroot}%{_bindir}/mi-pc-manager

install -Dpm0755 helper/mi-pc-manager-helper \
    %{buildroot}%{_libexecdir}/mi-pc-manager-helper
install -Dpm0755 helper/mi-pc-manager-package \
    %{buildroot}%{_libexecdir}/mi-pc-manager-package

install -Dpm0644 helper/io.github.mangogong.mipcmanager.policy \
    %{buildroot}%{_datadir}/polkit-1/actions/io.github.mangogong.mipcmanager.policy

install -Dpm0644 packaging/mi-pc-manager-lock.service \
    %{buildroot}%{_prefix}/lib/mi-pc-manager/mi-pc-manager-lock.service

install -d -m 0755 \
    %{buildroot}%{_prefix}/lib/mi-pc-manager/adapters \
    %{buildroot}%{_prefix}/lib/mi-pc-manager/modules \
    %{buildroot}%{_localstatedir}/lib/mi-pc-manager

install -Dpm0644 assets/mi-pc-manager.svg \
    %{buildroot}%{_datadir}/icons/hicolor/scalable/apps/mi-pc-manager.svg

install -Dpm0644 packaging/mi-pc-manager.desktop \
    %{buildroot}%{_datadir}/applications/mi-pc-manager.desktop
install -Dpm0644 packaging/mi-pc-manager-hub.desktop \
    %{buildroot}%{_datadir}/applications/mi-pc-manager-hub.desktop
install -Dpm0644 packaging/mi-pc-manager.metainfo.xml \
    %{buildroot}%{_datadir}/metainfo/io.github.mangogong.mipcmanager.metainfo.xml
sed -i 's|/usr/local/bin/mi-pc-manager|/usr/bin/mi-pc-manager|g' \
    %{buildroot}%{_datadir}/applications/mi-pc-manager.desktop \
    %{buildroot}%{_datadir}/applications/mi-pc-manager-hub.desktop

install -Dpm0755 packaging/bind-kde-hotkey.sh \
    %{buildroot}%{_datadir}/mi-pc-manager/bind-kde-hotkey.sh

install -Dpm0644 mi_pc_manager.pp \
    %{buildroot}%{_datadir}/selinux/packages/targeted/mi-pc-manager.pp

%post
if command -v semodule >/dev/null 2>&1; then
    if ! semodule -i %{_datadir}/selinux/packages/targeted/mi-pc-manager.pp \
            >/dev/null 2>&1; then
        echo "警告：无法加载 SELinux 策略模块，开机锁定可能需要手动授权" >&2
    fi
fi
if command -v restorecon >/dev/null 2>&1; then
    restorecon -RF /usr/lib/mi-pc-manager/modules >/dev/null 2>&1 || :
fi

if [ -x /usr/bin/systemctl ]; then
    # Migrate older packages that installed and enabled a persistent vendor
    # unit. The helper now installs the service from the template only while
    # an adapter is locked, and removes it again on unlock.
    /usr/bin/systemctl disable --now mi-pc-manager-lock.service >/dev/null 2>&1 || :
    rm -f /etc/systemd/system/mi-pc-manager-lock.service
    rm -f /etc/systemd/system/multi-user.target.wants/mi-pc-manager-lock.service
    if [ -f /var/lib/mi-pc-manager/locked-adapter ]; then
        install -d -m 0755 /etc/systemd/system
        install -m 0644 /usr/lib/mi-pc-manager/mi-pc-manager-lock.service \
            /etc/systemd/system/mi-pc-manager-lock.service
    fi
    /usr/bin/systemctl daemon-reload >/dev/null 2>&1 || :
    if [ -f /var/lib/mi-pc-manager/locked-adapter ]; then
        /usr/bin/systemctl enable mi-pc-manager-lock.service >/dev/null 2>&1 || :
    fi
fi

%preun
if [ "$1" -eq 0 ]; then
    if command -v semodule >/dev/null 2>&1; then
        semodule -r mi_pc_manager >/dev/null 2>&1 || :
    fi
    if command -v restorecon >/dev/null 2>&1 && \
            [ -d /usr/lib/mi-pc-manager/modules ]; then
        restorecon -RF /usr/lib/mi-pc-manager/modules >/dev/null 2>&1 || :
    fi
    if [ -x /usr/bin/systemctl ]; then
        /usr/bin/systemctl disable --now mi-pc-manager-lock.service >/dev/null 2>&1 || :
    fi
    rm -f /etc/systemd/system/mi-pc-manager-lock.service
    rm -f /etc/systemd/system/multi-user.target.wants/mi-pc-manager-lock.service
fi

%postun
if [ -x /usr/bin/systemctl ]; then
    /usr/bin/systemctl daemon-reload >/dev/null 2>&1 || :
fi

%files
%license LICENSE
%doc README.md NOTICE
%{_bindir}/mi-pc-manager
%{_libexecdir}/mi-pc-manager-helper
%{_libexecdir}/mi-pc-manager-package
%{_datadir}/polkit-1/actions/io.github.mangogong.mipcmanager.policy
%dir %{_prefix}/lib/mi-pc-manager
%{_prefix}/lib/mi-pc-manager/mi-pc-manager-lock.service
%dir %{_prefix}/lib/mi-pc-manager/adapters
%dir %{_prefix}/lib/mi-pc-manager/modules
%dir %{_localstatedir}/lib/mi-pc-manager
%{_datadir}/applications/mi-pc-manager.desktop
%{_datadir}/applications/mi-pc-manager-hub.desktop
%{_datadir}/metainfo/io.github.mangogong.mipcmanager.metainfo.xml
%{_datadir}/icons/hicolor/scalable/apps/mi-pc-manager.svg
%{_datadir}/mi-pc-manager/bind-kde-hotkey.sh
%{_datadir}/selinux/packages/targeted/mi-pc-manager.pp

%changelog
* Fri Jan 01 2027 sugar301 <https://github.com/sugar301> - 0.4.0-fc45
- Use the requested package version string 0.4.0-fc45. Because "fc45" sorts
  below the numeric release of the earlier packages, uninstall an existing
  mi-pc-manager before installing this release.
- Add sugar301 to the MITNC copyright notice while retaining MangoGong's
  original copyright.
- Set the RPM Packager and Vendor to sugar301 and add the project URL to
  the package description.
- Add AppStream metadata so software centers show sugar301 as the
  developer instead of an unknown author.
- Add a SELinux file-context policy module that labels adapter modules as
  modules_object_t, so the unconfined_service_t boot service can load them.

* Fri Jan 01 2027 sugar301 <https://github.com/sugar301> - 0.4.0-4
- Install and enable the boot-load service only while an adapter is locked.
- Disable and remove the service again on unlock; no boot check remains.

* Fri Jan 01 2027 sugar301 <https://github.com/sugar301> - 0.4.0-3
- Clarify that reboot keeps the adapter lock and does not restore stock drivers; only unlock restores stock.

* Fri Jan 01 2027 sugar301 <https://github.com/sugar301> - 0.4.0-2
- Unload insmod'ed adapter modules with rmmod before restoring stock drivers.
- Round the left corners of the frameless window and fix the Overview microphone toggle.

* Fri Jan 01 2027 sugar301 <https://github.com/sugar301> - 0.4.0-1
- Package the generic Qt6 application, helper, Polkit policy and lock service.
- Hardware adapters are delivered as separately imported archives.
