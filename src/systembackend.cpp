// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "systembackend.h"
#include "adapters.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>
#include <QVariantMap>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>

namespace {
constexpr auto kWmiDeviceDir = "/sys/bus/wmi/devices/B60BFB48-3E5B-49E4-A0E9-8CFFE1B3434B-4";
constexpr auto kMicLedPath = "/sys/class/leds/xiaomi::micmute/brightness";
constexpr auto kInstalledHelper = "/usr/libexec/mi-pc-manager-helper";
}

SystemBackend::SystemBackend(QObject *parent)
    : QObject(parent),
      m_wmiPath(QString::fromLatin1(kWmiDeviceDir))
{
    loadStaticInfo();
    m_secureBoot = detectSecureBoot();
    m_batteryPath = findBatteryPath();
    m_coreTempPath = findCoreTempPath();
    {
        QSettings settings;
        m_selectedAdapterId = settings.value(QStringLiteral("adapter/selectedId")).toString();
    }

    refreshNow();
    refreshAdapters();
    refreshDisplay();
    refreshTopProcesses();
    setupKbdBacklightWatcher();

    connect(&m_pollTimer, &QTimer::timeout, this, &SystemBackend::refreshNow);
    m_pollTimer.start(2000);
}

SystemBackend::~SystemBackend()
{
    closeKbdBacklightWatcher();
}

void SystemBackend::closeKbdBacklightWatcher()
{
    if (m_kbdBlNotifier) {
        m_kbdBlNotifier->setEnabled(false);
        delete m_kbdBlNotifier;
        m_kbdBlNotifier = nullptr;
    }
    if (m_kbdBlFd >= 0) {
        ::close(m_kbdBlFd);
        m_kbdBlFd = -1;
    }
}

void SystemBackend::setupKbdBacklightWatcher()
{
    if (m_kbdBlFd >= 0)
        return;

    const QByteArray path = (m_wmiPath + QStringLiteral("/kbd_backlight_mode")).toLocal8Bit();
    const int fd = ::open(path.constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return;

    // Initial read clears pending POLLPRI so QSocketNotifier only wakes on real sysfs_notify()
    char buf[64] = {};
    const ssize_t n = ::pread(fd, buf, sizeof(buf) - 1, 0);
    if (n > 0) {
        m_kbdBacklightMode = QString::fromLatin1(buf, static_cast<int>(n)).trimmed();
    }

    m_kbdBlFd = fd;
    m_kbdBlNotifier = new QSocketNotifier(m_kbdBlFd, QSocketNotifier::Exception, this);
    connect(m_kbdBlNotifier, &QSocketNotifier::activated, this, &SystemBackend::onKbdBacklightNotified);
}

void SystemBackend::onKbdBacklightNotified()
{
    if (m_kbdBlFd < 0)
        return;

    char buf[64] = {};
    const ssize_t n = ::pread(m_kbdBlFd, buf, sizeof(buf) - 1, 0);
    if (n <= 0) {
        closeKbdBacklightWatcher();
        return;
    }

    const QString mode = QString::fromLatin1(buf, static_cast<int>(n)).trimmed();
    if (mode.isEmpty())
        return;

    m_kbdBacklightMode = mode;
    emit dataChanged();

    QString label;
    if (mode == QStringLiteral("off"))
        label = QStringLiteral("关闭");
    else if (mode == QStringLiteral("low"))
        label = QStringLiteral("低亮");
    else if (mode == QStringLiteral("high"))
        label = QStringLiteral("高亮");
    else if (mode == QStringLiteral("auto"))
        label = QStringLiteral("自适应");

    if (!label.isEmpty()) {
        showKdeTextOsd(QStringLiteral("input-keyboard-brightness"),
                       QStringLiteral("键盘背光：") + label);
    }
}

void SystemBackend::showKdeTextOsd(const QString &icon, const QString &text)
{
    QDBusInterface osd(QStringLiteral("org.kde.plasmashell"),
                       QStringLiteral("/org/kde/osdService"),
                       QStringLiteral("org.kde.osdService"),
                       QDBusConnection::sessionBus());
    if (osd.isValid())
        osd.call(QDBus::NoBlock, QStringLiteral("showText"), icon, text);
}

QString SystemBackend::readTextFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(f.readAll()).trimmed();
}

QString SystemBackend::findFirstExecutable(const QStringList &names)
{
    for (const QString &name : names) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty())
            return found;
    }
    return {};
}

bool SystemBackend::launchFirstAvailable(const QStringList &candidates,
                                         const QStringList &args,
                                         const QString &okMsg,
                                         const QString &missingMsg)
{
    const QString exe = findFirstExecutable(candidates);
    if (exe.isEmpty()) {
        setStatus(missingMsg);
        return false;
    }

    // When the desktop launched the application as a KDE systemd app unit,
    // direct children inherit its cgroup. A long-lived helper tool (for
    // example plasma-systemmonitor) would then keep the app-*.service active
    // after the main window and tray have exited. Put desktop tools into an
    // independent transient user service so they do not hold the app unit.
    const QString systemdRun = QStandardPaths::findExecutable(QStringLiteral("systemd-run"));
    if (!systemdRun.isEmpty()) {
        QStringList runArgs = {
            QStringLiteral("--user"),
            QStringLiteral("--quiet"),
            QStringLiteral("--collect"),
            QStringLiteral("--service-type=exec"),
            QStringLiteral("--no-block"),
            QStringLiteral("--description=Mi PC Manager tool: ") +
                QFileInfo(exe).fileName(),
            QStringLiteral("--"),
            exe,
        };
        runArgs += args;
        if (QProcess::startDetached(systemdRun, runArgs)) {
            if (!okMsg.isEmpty())
                setStatus(okMsg);
            return true;
        }
    }

    if (QProcess::startDetached(exe, args)) {
        if (!okMsg.isEmpty())
            setStatus(okMsg);
        return true;
    }
    setStatus(QStringLiteral("启动失败: ") + QFileInfo(exe).fileName());
    return false;
}

void SystemBackend::loadStaticInfo()
{
    m_productName = readTextFile(QStringLiteral("/sys/class/dmi/id/product_name"));
    if (m_productName.isEmpty())
        m_productName = QStringLiteral("Xiaomi / RedmiBook");

    m_sysVendor = readTextFile(QStringLiteral("/sys/class/dmi/id/sys_vendor"));
    m_boardName = readTextFile(QStringLiteral("/sys/class/dmi/id/board_name"));
    m_biosVersion = readTextFile(QStringLiteral("/sys/class/dmi/id/bios_version"));
    m_kernelVersion = QSysInfo::kernelVersion();
    m_hostName = QSysInfo::machineHostName();

    m_userName = qEnvironmentVariable("USER");
    if (m_userName.isEmpty())
        m_userName = QDir::home().dirName();

    const QStringList avatarCandidates = {
        QDir::homePath() + QStringLiteral("/.face.icon"),
        QDir::homePath() + QStringLiteral("/.face"),
    };
    for (const QString &p : avatarCandidates) {
        if (QFileInfo::exists(p) && QFileInfo(p).size() > 0) {
            m_userAvatarPath = QUrl::fromLocalFile(p).toString();
            break;
        }
    }

    QFile cpuinfo(QStringLiteral("/proc/cpuinfo"));
    if (cpuinfo.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QList<QByteArray> lines = cpuinfo.readAll().split('\n');
        for (const QByteArray &line : lines) {
            if (line.startsWith("model name")) {
                const int colon = line.indexOf(':');
                if (colon >= 0) {
                    m_cpuModel = QString::fromUtf8(line.mid(colon + 1)).trimmed();
                    break;
                }
            }
        }
    }
    if (m_cpuModel.isEmpty())
        m_cpuModel = QSysInfo::currentCpuArchitecture();
}

QString SystemBackend::findBatteryPath() const
{
    QDir psDir(QStringLiteral("/sys/class/power_supply"));
    const QStringList entries = psDir.entryList({QStringLiteral("BAT*")}, QDir::Dirs);
    if (!entries.isEmpty())
        return psDir.absoluteFilePath(entries.first());
    return {};
}

QString SystemBackend::findCoreTempPath() const
{
    QDir hwDir(QStringLiteral("/sys/class/hwmon"));
    const QStringList entries = hwDir.entryList({QStringLiteral("hwmon*")}, QDir::Dirs);
    for (const QString &entry : entries) {
        const QString base = hwDir.absoluteFilePath(entry);
        const QString name = readTextFile(base + QStringLiteral("/name"));
        if (name == QStringLiteral("coretemp") || name == QStringLiteral("k10temp") ||
            name == QStringLiteral("zenpower")) {
            const QString t1 = base + QStringLiteral("/temp1_input");
            if (QFileInfo::exists(t1))
                return t1;
        }
    }
    return {};
}

QString SystemBackend::findHelperPath() const
{
    // Only root-owned, non-user-writable installed helpers are trusted.
    // Never fall back to appDir or anything under the user's HOME, otherwise
    // pkexec could be tricked into running a user-controlled script as root.
    const QStringList candidates = {
        QString::fromLatin1(kInstalledHelper),
        QStringLiteral("/usr/lib/mi-pc-manager/mi-pc-manager-helper"),
        QStringLiteral("/usr/local/libexec/mi-pc-manager-helper"),
    };
    for (const QString &c : candidates) {
        if (isRootOwnedHelper(c))
            return QFileInfo(c).canonicalFilePath();
    }
    return {};
}

bool SystemBackend::isRootOwnedHelper(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || !info.isExecutable() || info.isSymLink())
        return false;
    if (info.ownerId() != 0)
        return false;
    const QFile::Permissions perms = info.permissions();
    return !(perms & (QFileDevice::WriteGroup | QFileDevice::WriteOther));
}

bool SystemBackend::detectSecureBoot()
{
    QDir dir(QStringLiteral("/sys/firmware/efi/efivars"));
    const QStringList entries =
        dir.entryList({QStringLiteral("SecureBoot-*")}, QDir::Files);
    if (entries.isEmpty())
        return false;
    QFile f(dir.absoluteFilePath(entries.first()));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray data = f.read(5);
    return data.size() >= 5 && static_cast<quint8>(data.at(4)) == 1;
}

QString SystemBackend::detectActiveDriver()
{
    auto driverOf = [](const QString &deviceDir) -> QString {
        const QFileInfo link(deviceDir + QStringLiteral("/driver"));
        if (link.exists() && link.isSymLink())
            return QFileInfo(link.symLinkTarget()).fileName();
        return {};
    };

    const QString driver = driverOf(QString::fromLatin1(kWmiDeviceDir));
    return driver.isEmpty() ? QStringLiteral("未加载") : driver;
}

QString SystemBackend::readPowerProfileDBus() const
{
    const struct {
        const char *service;
        const char *path;
        const char *iface;
    } backends[] = {
        {"org.freedesktop.UPower.PowerProfiles", "/org/freedesktop/UPower/PowerProfiles",
         "org.freedesktop.UPower.PowerProfiles"},
        {"net.hadess.PowerProfiles", "/net/hadess/PowerProfiles",
         "net.hadess.PowerProfiles"},
    };

    for (const auto &b : backends) {
        QDBusInterface props(QString::fromLatin1(b.service),
                             QString::fromLatin1(b.path),
                             QStringLiteral("org.freedesktop.DBus.Properties"),
                             QDBusConnection::systemBus());
        if (!props.isValid())
            continue;
        QDBusReply<QDBusVariant> reply = props.call(
            QStringLiteral("Get"), QString::fromLatin1(b.iface),
            QStringLiteral("ActiveProfile"));
        if (reply.isValid()) {
            const QString val = reply.value().variant().toString();
            if (!val.isEmpty())
                return val;
        }
    }

    const QString fallback = readTextFile(QStringLiteral("/sys/firmware/acpi/platform_profile"));
    if (fallback == QStringLiteral("low-power") || fallback == QStringLiteral("quiet"))
        return QStringLiteral("power-saver");
    if (!fallback.isEmpty())
        return fallback;
    return QStringLiteral("balanced");
}

void SystemBackend::refreshMemoryInfo()
{
    QFile f(QStringLiteral("/proc/meminfo"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;

    double totalKb = 0.0;
    double availKb = 0.0;
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray &line : lines) {
        if (line.startsWith("MemTotal:")) {
            const QList<QByteArray> parts = line.simplified().split(' ');
            if (parts.size() >= 2)
                totalKb = parts.at(1).toDouble();
        } else if (line.startsWith("MemAvailable:")) {
            const QList<QByteArray> parts = line.simplified().split(' ');
            if (parts.size() >= 2)
                availKb = parts.at(1).toDouble();
        }
        if (totalKb > 0 && availKb > 0)
            break;
    }

    if (totalKb > 0) {
        const double usedKb = qMax(0.0, totalKb - availKb);
        m_memTotalGb = totalKb / (1024.0 * 1024.0);
        m_memUsedGb = usedKb / (1024.0 * 1024.0);
        m_memUsagePct = qBound(0, static_cast<int>(std::lround((usedKb / totalKb) * 100.0)), 100);
    }
}

void SystemBackend::refreshTopProcesses()
{
    const QString ps = QStandardPaths::findExecutable(QStringLiteral("ps"));
    if (ps.isEmpty())
        return;

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput());
        proc->deleteLater();
        if (exitCode != 0)
            return;

        QVariantList list;
        const QStringList lines = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            const QStringList cols = line.simplified().split(QLatin1Char(' '));
            if (cols.size() < 4)
                continue;
            const QString pid = cols.at(0);
            const double cpu = cols.at(1).toDouble();
            const double mem = cols.at(2).toDouble();
            const QString comm = cols.mid(3).join(QLatin1Char(' '));
            if (comm == QStringLiteral("ps"))
                continue;

            QVariantMap item;
            item[QStringLiteral("pid")] = pid;
            item[QStringLiteral("cpu")] = cpu;
            item[QStringLiteral("mem")] = mem;
            item[QStringLiteral("name")] = comm;
            item[QStringLiteral("high")] = (cpu >= 20.0);
            list.append(item);
            if (list.size() >= 5)
                break;
        }
        m_topProcesses = list;
        emit processesChanged();
    });

    proc->start(ps, {QStringLiteral("-eo"), QStringLiteral("pid,pcpu,pmem,comm"),
                     QStringLiteral("--no-headers"), QStringLiteral("--sort=-pcpu")});
}

void SystemBackend::refreshMicState()
{
    bool ok = false;
    m_micLedAutoSync = QFileInfo::exists(QString::fromLatin1(kMicLedPath));
    if (m_micLedAutoSync) {
        const int ledVal = readTextFile(QString::fromLatin1(kMicLedPath)).toInt(&ok);
        m_micMuteLed = ok ? (ledVal > 0 ? 1 : 0) : -1;
    } else {
        const int ledVal = readTextFile(m_wmiPath + QStringLiteral("/mic_mute_led")).toInt(&ok);
        m_micMuteLed = ok ? ledVal : -1;
    }

    const QString wpctl = QStandardPaths::findExecutable(QStringLiteral("wpctl"));
    m_micControlAvailable = !wpctl.isEmpty();
    if (!m_micControlAvailable)
        return;

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput());
        proc->deleteLater();
        if (exitCode == 0) {
            const bool muted = out.contains(QStringLiteral("[MUTED]"));
            if (muted != m_micMuted) {
                m_micMuted = muted;
                emit dataChanged();
            }
        }
    });
    proc->start(wpctl, {QStringLiteral("get-volume"), QStringLiteral("@DEFAULT_AUDIO_SOURCE@")});
}

void SystemBackend::refreshNow()
{
    m_wmiDriverName = detectActiveDriver();

    m_acOnline = (readTextFile(QStringLiteral("/sys/class/power_supply/ADP1/online")) == QStringLiteral("1")) ||
                 (readTextFile(QStringLiteral("/sys/class/power_supply/AC/online")) == QStringLiteral("1"));

    if (!m_batteryPath.isEmpty()) {
        bool ok = false;
        const int cap = readTextFile(m_batteryPath + QStringLiteral("/capacity")).toInt(&ok);
        if (ok)
            m_batteryCapacity = cap;

        const QString status = readTextFile(m_batteryPath + QStringLiteral("/status"));
        if (!status.isEmpty())
            m_batteryStatus = status;

        const double powerUw = readTextFile(m_batteryPath + QStringLiteral("/power_now")).toDouble(&ok);
        m_batteryPowerW = ok ? (powerUw / 1e6) : 0.0;

        const int cycles = readTextFile(m_batteryPath + QStringLiteral("/cycle_count")).toInt(&ok);
        m_batteryCycleCount = ok ? cycles : -1;

        const double designUwh = readTextFile(m_batteryPath + QStringLiteral("/energy_full_design")).toDouble(&ok);
        if (ok)
            m_batteryDesignWh = designUwh / 1e6;

        const double fullUwh = readTextFile(m_batteryPath + QStringLiteral("/energy_full")).toDouble(&ok);
        if (ok)
            m_batteryFullWh = fullUwh / 1e6;

        m_chargeLimitMode.clear();
        m_chargeLimit = -1;

        const bool hasThreshold = QFileInfo::exists(
            m_batteryPath + QStringLiteral("/charge_control_end_threshold"));
        const bool hasChargeTypes = QFileInfo::exists(
            m_batteryPath + QStringLiteral("/charge_types"));

        if (hasThreshold) {
            const int thresh = readTextFile(
                m_batteryPath + QStringLiteral("/charge_control_end_threshold")).toInt(&ok);
            if (ok) {
                m_chargeLimitMode = QStringLiteral("threshold");
                m_chargeLimit = thresh;
            }
        } else if (hasChargeTypes) {
            m_chargeLimitMode = QStringLiteral("charge-types");
        }

        const QString typesStr = readTextFile(m_batteryPath + QStringLiteral("/charge_types"));
        static const QRegularExpression activeTypeRe(QStringLiteral("\\[([^\\]]+)\\]"));
        const auto match = activeTypeRe.match(typesStr);
        m_chargeType = match.hasMatch() ? match.captured(1) : QString();

        if (m_chargeLimitMode == QStringLiteral("charge-types")) {
            const QString active = m_chargeType.trimmed();
            if (active == QStringLiteral("Long_Life") || active == QStringLiteral("Long Life"))
                m_chargeLimit = 80;
            else if (active == QStringLiteral("Standard"))
                m_chargeLimit = 100;
        }
    }

    bool ok = false;
    const int wmiSoh = readTextFile(m_wmiPath + QStringLiteral("/battery_soh")).toInt(&ok);
    if (ok && wmiSoh > 0 && wmiSoh <= 100) {
        m_batterySoh = wmiSoh;
    } else if (m_batteryDesignWh > 0.1 && m_batteryFullWh > 0.1) {
        m_batterySoh = qBound(1, static_cast<int>(std::lround((m_batteryFullWh / m_batteryDesignWh) * 100.0)), 100);
    }

    const int watts = readTextFile(m_wmiPath + QStringLiteral("/charger_wattage")).toInt(&ok);
    m_chargerWattage = ok ? watts : -1;
    const int highPower = readTextFile(m_wmiPath + QStringLiteral("/charger_high_power")).toInt(&ok);
    m_chargerHighPower = ok ? highPower : -1;

    m_rawPerfMode = readTextFile(m_wmiPath + QStringLiteral("/performance_mode_raw"));

    const QString kbdMode = readTextFile(m_wmiPath + QStringLiteral("/kbd_backlight_mode"));
    if (!kbdMode.isEmpty()) {
        m_kbdBacklightMode = kbdMode;
        if (m_kbdBlFd < 0)
            setupKbdBacklightWatcher();
    } else {
        closeKbdBacklightWatcher();
        m_kbdBacklightMode.clear();
    }

    refreshMemoryInfo();
    refreshMicState();

    m_performanceProfile = readPowerProfileDBus();

    if (!m_coreTempPath.isEmpty()) {
        const double milliC = readTextFile(m_coreTempPath).toDouble(&ok);
        if (ok)
            m_cpuTempC = milliC / 1000.0;
    }

    QDir cpuDir(QStringLiteral("/sys/devices/system/cpu/cpufreq"));
    const QStringList policies = cpuDir.entryList({QStringLiteral("policy*")}, QDir::Dirs);
    double freqSum = 0.0;
    int freqCount = 0;
    for (const QString &p : policies) {
        const double khz = readTextFile(cpuDir.absoluteFilePath(p) + QStringLiteral("/scaling_cur_freq")).toDouble(&ok);
        if (ok && khz > 0) {
            freqSum += khz;
            ++freqCount;
        }
    }
    if (freqCount > 0)
        m_cpuFreqGhz = (freqSum / freqCount) / 1e6;

    emit dataChanged();
}

void SystemBackend::refreshAdapters()
{
    AdapterContext ctx;
    ctx.sysVendor = m_sysVendor;
    ctx.productName = m_productName;
    ctx.boardName = m_boardName;
    ctx.kernelRelease = QSysInfo::kernelVersion();
    ctx.activeDriver = m_wmiDriverName;
    ctx.secureBoot = m_secureBoot;
    ctx.hasChargeTypes = QFileInfo::exists(
        m_batteryPath + QStringLiteral("/charge_types"));
    ctx.hasMaxPower = readTextFile(QStringLiteral(
                                      "/sys/class/platform-profile/platform-profile-0/choices"))
                          .split(QLatin1Char(' '), Qt::SkipEmptyParts)
                          .contains(QStringLiteral("max-power"));

    m_activeAdapterId = AdapterRegistry::activeAdapterId(ctx);
    m_helperAvailable = !findHelperPath().isEmpty();
    if (!AdapterRegistry::isValidId(m_selectedAdapterId))
        m_selectedAdapterId = AdapterRegistry::defaultSelection(ctx);

    m_adapters = AdapterRegistry::detect(ctx, m_selectedAdapterId);
    emit adaptersChanged();
}

QString SystemBackend::kernelControlState() const
{
    if (!m_activeAdapterId.isEmpty())
        return QStringLiteral("locked");
    for (const QVariant &v : m_adapters) {
        const QVariantMap adapter = v.toMap();
        if (adapter.value(QStringLiteral("id")).toString() != m_selectedAdapterId)
            continue;
        if (adapter.value(QStringLiteral("generic")).toBool())
            return QStringLiteral("stock");
        if (!adapter.value(QStringLiteral("matched")).toBool())
            return QStringLiteral("incompatible");
        if (!adapter.value(QStringLiteral("needsKernel")).toBool())
            return QStringLiteral("stock");
        if (adapter.value(QStringLiteral("canLock")).toBool())
            return m_helperAvailable ? QStringLiteral("ready")
                                     : QStringLiteral("needs-helper");
        return adapter.value(QStringLiteral("stateKey")).toString();
    }
    return QStringLiteral("stock");
}

void SystemBackend::selectAdapter(const QString &id)
{
    if (!AdapterRegistry::isValidId(id)) {
        setStatus(QStringLiteral("未知的适配器：") + id);
        return;
    }
    if (m_selectedAdapterId == id)
        return;

    // Selecting never touches the kernel. It only changes what the user sees
    // and which adapter the "开启锁定" button would target.
    m_selectedAdapterId = id;
    QSettings settings;
    settings.setValue(QStringLiteral("adapter/selectedId"), id);
    refreshAdapters();
    setStatus(QStringLiteral("已选择：") + AdapterRegistry::adapterName(id));
}

void SystemBackend::enableAdapter()
{
    if (m_busy)
        return;

    QVariantMap selected;
    for (const QVariant &v : m_adapters) {
        const QVariantMap adapter = v.toMap();
        if (adapter.value(QStringLiteral("id")).toString() == m_selectedAdapterId) {
            selected = adapter;
            break;
        }
    }
    if (selected.isEmpty())
        return;

    if (selected.value(QStringLiteral("generic")).toBool()) {
        setStatus(QStringLiteral("该适配器不需要内核控制"));
        return;
    }
    if (!selected.value(QStringLiteral("needsKernel")).toBool()) {
        setStatus(QStringLiteral("该适配器不需要内核控制"));
        return;
    }
    if (!selected.value(QStringLiteral("matched")).toBool()) {
        setStatus(QStringLiteral("该适配器与当前机型不匹配，无法开启"));
        return;
    }
    if (selected.value(QStringLiteral("active")).toBool()) {
        setStatus(QStringLiteral("该适配器已经开启"));
        return;
    }
    if (!m_activeAdapterId.isEmpty()) {
        setStatus(QStringLiteral("已有其他适配器处于锁定状态，请先解除锁定"));
        return;
    }
    if (!m_helperAvailable) {
        setStatus(QStringLiteral("找不到已安装的提权助手，请先运行 sudo bash packaging/install-local.sh"));
        return;
    }
    if (!selected.value(QStringLiteral("canLock")).toBool()) {
        setStatus(QStringLiteral("无法开启：") +
                  selected.value(QStringLiteral("moduleDetail")).toString());
        return;
    }

    const QString id = selected.value(QStringLiteral("id")).toString();
    runHelper({QStringLiteral("lock-adapter"), id},
              QStringLiteral("已开启内核锁定并注册开机服务（重启后保持，直到手动解除）：") +
                  selected.value(QStringLiteral("name")).toString(),
              QStringLiteral("开启锁定失败"),
              [this]() { refreshAdapters(); });
}

void SystemBackend::disableAdapter()
{
    if (m_busy)
        return;
    if (m_activeAdapterId.isEmpty()) {
        setStatus(QStringLiteral("当前没有启用内核控制"));
        return;
    }

    const QString id = m_activeAdapterId;
    runHelper({QStringLiteral("unlock-adapter"), id},
              QStringLiteral("已解除锁定，原厂驱动已恢复，开机服务已移除"),
              QStringLiteral("解除锁定失败"),
              [this]() { refreshAdapters(); });
}

void SystemBackend::importAdapterPackage(const QUrl &fileUrl)
{
    if (m_busy)
        return;

    const QUrl url = fileUrl.isLocalFile() ? fileUrl
                                           : QUrl::fromUserInput(fileUrl.toString());
    const QString path = url.isLocalFile() ? url.toLocalFile() : QString();
    if (path.isEmpty() || !QFileInfo(path).isFile()) {
        setStatus(QStringLiteral("找不到适配器包文件"));
        return;
    }

    const QString absolutePath = QFileInfo(path).absoluteFilePath();
    runHelper({QStringLiteral("install-adapter"), absolutePath},
              QStringLiteral("适配器包已导入；选择它后可点击“开启锁定”"),
              QStringLiteral("导入适配器包失败"),
              [this]() { refreshAdapters(); });
}

void SystemBackend::refreshDisplay()
{
    const QString kscreen = QStandardPaths::findExecutable(QStringLiteral("kscreen-doctor"));
    if (kscreen.isEmpty())
        return;

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString raw = QString::fromUtf8(proc->readAllStandardOutput());
        proc->deleteLater();
        if (exitCode != 0)
            return;

        QString clean = raw;
        static const QRegularExpression ansiRe(QStringLiteral("\x1b\\[[0-9;]*m"));
        clean.remove(ansiRe);

        QString currentOut;
        QString modesLine;
        const QStringList lines = clean.split(QLatin1Char('\n'));
        for (const QString &line : lines) {
            static const QRegularExpression outRe(QStringLiteral("^Output:\\s+\\d+\\s+(\\S+)"));
            const auto outMatch = outRe.match(line);
            if (outMatch.hasMatch()) {
                currentOut = outMatch.captured(1);
                continue;
            }
            if (!currentOut.isEmpty() && line.contains(QStringLiteral("Modes:"))) {
                modesLine = line;
                if (currentOut.startsWith(QStringLiteral("eDP")))
                    break;
            }
        }

        if (currentOut.isEmpty() || modesLine.isEmpty())
            return;

        static const QRegularExpression modeRe(
            QStringLiteral("(\\d+):(\\d+x\\d+)@(\\d+\\.\\d+)([*!]*)"));

        struct ParsedMode {
            QString id;
            QString res;
            int hz;
            bool active;
        };
        QList<ParsedMode> allModes;
        QString activeRes;
        int activeHz = 0;

        auto it = modeRe.globalMatch(modesLine);
        while (it.hasNext()) {
            const auto m = it.next();
            ParsedMode pm;
            pm.id = m.captured(1);
            pm.res = m.captured(2);
            pm.hz = static_cast<int>(std::lround(m.captured(3).toDouble()));
            pm.active = m.captured(4).contains(QLatin1Char('*'));
            if (pm.active) {
                activeRes = pm.res;
                activeHz = pm.hz;
            }
            allModes.append(pm);
        }

        if (activeRes.isEmpty() && !allModes.isEmpty())
            activeRes = allModes.first().res;

        QVariantList filtered;
        QSet<int> seenHz;
        int maxHz = activeHz;
        for (const auto &pm : allModes) {
            if (pm.res != activeRes || seenHz.contains(pm.hz))
                continue;
            seenHz.insert(pm.hz);
            maxHz = qMax(maxHz, pm.hz);
            QVariantMap item;
            item[QStringLiteral("modeId")] = pm.id;
            item[QStringLiteral("hz")] = pm.hz;
            item[QStringLiteral("label")] = QStringLiteral("%1 Hz").arg(pm.hz);
            item[QStringLiteral("active")] = pm.active;
            filtered.append(item);
        }

        m_displayName = currentOut;
        m_displayResolution = activeRes;
        m_currentRefreshRate = activeHz;
        m_maxRefreshRate = maxHz;
        m_refreshModes = filtered;
        emit displayChanged();
    });

    proc->start(kscreen, {QStringLiteral("-o")});
}

void SystemBackend::setPerformanceProfile(const QString &profile)
{
    if (profile != QStringLiteral("power-saver") &&
        profile != QStringLiteral("balanced") &&
        profile != QStringLiteral("performance")) {
        setStatus(QStringLiteral("不支持的性能模式: ") + profile);
        return;
    }

    const struct {
        const char *service;
        const char *path;
        const char *iface;
    } backends[] = {
        {"org.freedesktop.UPower.PowerProfiles", "/org/freedesktop/UPower/PowerProfiles",
         "org.freedesktop.UPower.PowerProfiles"},
        {"net.hadess.PowerProfiles", "/net/hadess/PowerProfiles",
         "net.hadess.PowerProfiles"},
    };

    for (const auto &b : backends) {
        QDBusInterface props(QString::fromLatin1(b.service),
                             QString::fromLatin1(b.path),
                             QStringLiteral("org.freedesktop.DBus.Properties"),
                             QDBusConnection::systemBus());
        if (!props.isValid())
            continue;
        QDBusMessage reply = props.call(
            QStringLiteral("Set"),
            QString::fromLatin1(b.iface),
            QStringLiteral("ActiveProfile"),
            QVariant::fromValue(QDBusVariant(profile)));
        if (reply.type() != QDBusMessage::ErrorMessage) {
            QString cn = QStringLiteral("均衡模式");
            if (profile == QStringLiteral("power-saver"))
                cn = QStringLiteral("静谧模式");
            else if (profile == QStringLiteral("performance"))
                cn = QStringLiteral("极速模式");
            setStatus(QStringLiteral("已切换至") + cn);
            QTimer::singleShot(150, this, &SystemBackend::refreshNow);
            return;
        }
    }

    setStatus(QStringLiteral("切换性能模式失败：请检查 power-profiles-daemon 是否运行"));
}

void SystemBackend::cyclePerformanceProfile()
{
    if (m_performanceProfile == QStringLiteral("power-saver"))
        setPerformanceProfile(QStringLiteral("balanced"));
    else if (m_performanceProfile == QStringLiteral("balanced"))
        setPerformanceProfile(QStringLiteral("performance"));
    else
        setPerformanceProfile(QStringLiteral("power-saver"));
}

void SystemBackend::runHelper(const QStringList &args, const QString &okMsg,
                              const QString &failMsg, const std::function<void()> &onDone)
{
    const QString helper = findHelperPath();
    if (helper.isEmpty()) {
        setStatus(QStringLiteral("找不到提权助手脚本 mi-pc-manager-helper"));
        return;
    }
    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (pkexec.isEmpty()) {
        setStatus(QStringLiteral("系统缺少 pkexec，无法执行硬件写入"));
        return;
    }

    setBusy(true);
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this,
            [this, proc, okMsg, failMsg, onDone](int exitCode, QProcess::ExitStatus) {
                const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();
                setBusy(false);
                if (exitCode == 0) {
                    setStatus(okMsg);
                } else if (exitCode == 126 || exitCode == 127) {
                    setStatus(QStringLiteral("已取消管理员授权"));
                } else {
                    setStatus(err.isEmpty() ? failMsg : (failMsg + QStringLiteral("：") + err));
                }
                refreshNow();
                if (onDone)
                    onDone();
            });

    QStringList fullArgs;
    fullArgs << helper << args;
    proc->start(pkexec, fullArgs);
}

void SystemBackend::setChargeLimit(int percent)
{
    if (m_chargeLimitMode.isEmpty()) {
        setStatus(QStringLiteral("当前没有可用的充电上限接口，请先在“适配”页开启内核控制"));
        return;
    }

    if (m_chargeLimitMode == QStringLiteral("charge-types")) {
        // Some hardware only supports a fixed 80% cap exposed as a charge type.
        if (percent != 80 && percent != 100) {
            setStatus(QStringLiteral("当前机型仅支持 80% 与 100% 两档"));
            return;
        }
        const QString type = percent == 80 ? QStringLiteral("Long Life")
                                           : QStringLiteral("Standard");
        runHelper({QStringLiteral("set-charge-type"), type},
                  percent == 80 ? QStringLiteral("已开启 80% 充电上限")
                                : QStringLiteral("已关闭充电上限（充满至 100%）"),
                  QStringLiteral("设置充电上限失败"));
        return;
    }

    static const QSet<int> allowed = {40, 50, 60, 70, 80, 90, 100};
    if (!allowed.contains(percent)) {
        setStatus(QStringLiteral("不支持的充电上限：%1%").arg(percent));
        return;
    }
    runHelper({QStringLiteral("set-charge-limit"), QString::number(percent)},
              QStringLiteral("电池充电上限已设为 %1%").arg(percent),
              QStringLiteral("设置充电上限失败"));
}

void SystemBackend::toggleChargeProtection()
{
    if (!chargeLimitSupported()) {
        setStatus(QStringLiteral("当前没有可用的充电上限接口，请先在“适配”页开启内核控制"));
        return;
    }
    setChargeLimit(m_chargeLimit < 100 ? 100 : 80);
}

void SystemBackend::setMicMuted(bool muted)
{
    const QString wpctl = QStandardPaths::findExecutable(QStringLiteral("wpctl"));
    if (wpctl.isEmpty()) {
        setStatus(QStringLiteral("未找到 wpctl（WirePlumber / PipeWire）"));
        return;
    }

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, muted](int exitCode, QProcess::ExitStatus) {
        proc->deleteLater();
        if (exitCode == 0) {
            m_micMuted = muted;
            setStatus(muted ? QStringLiteral("已静音麦克风（键盘灯自动联动）")
                            : QStringLiteral("已取消麦克风静音"));
            QTimer::singleShot(120, this, &SystemBackend::refreshNow);
        } else {
            setStatus(QStringLiteral("切换麦克风静音失败"));
        }
    });
    proc->start(wpctl, {QStringLiteral("set-mute"),
                        QStringLiteral("@DEFAULT_AUDIO_SOURCE@"),
                        muted ? QStringLiteral("1") : QStringLiteral("0")});
}

void SystemBackend::setRefreshRate(const QString &modeId)
{
    if (m_displayName.isEmpty() || modeId.isEmpty())
        return;
    const QString kscreen = QStandardPaths::findExecutable(QStringLiteral("kscreen-doctor"));
    if (kscreen.isEmpty()) {
        setStatus(QStringLiteral("未找到 kscreen-doctor（仅支持 KDE Plasma）"));
        return;
    }

    setBusy(true);
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        proc->deleteLater();
        setBusy(false);
        if (exitCode == 0) {
            setStatus(QStringLiteral("已切换屏幕刷新率"));
            QTimer::singleShot(300, this, &SystemBackend::refreshDisplay);
        } else {
            setStatus(QStringLiteral("切换刷新率失败"));
        }
    });
    proc->start(kscreen, {QStringLiteral("output.%1.mode.%2").arg(m_displayName, modeId)});
}

void SystemBackend::toggleRefreshRate()
{
    if (m_refreshModes.size() < 2) {
        setStatus(QStringLiteral("未检测到多个可用刷新率"));
        return;
    }
    QString highId;
    int highHz = 0;
    QString lowId;
    int lowHz = 9999;

    for (const QVariant &v : m_refreshModes) {
        const QVariantMap m = v.toMap();
        const int hz = m.value(QStringLiteral("hz")).toInt();
        const QString id = m.value(QStringLiteral("modeId")).toString();
        if (hz > highHz) {
            highHz = hz;
            highId = id;
        }
        if (hz == 60) {
            lowHz = 60;
            lowId = id;
        } else if (lowHz != 60 && hz < lowHz) {
            lowHz = hz;
            lowId = id;
        }
    }

    if (m_currentRefreshRate >= 90 && !lowId.isEmpty())
        setRefreshRate(lowId);
    else if (!highId.isEmpty())
        setRefreshRate(highId);
}

void SystemBackend::applyPowerSavePreset()
{
    setPerformanceProfile(QStringLiteral("power-saver"));
    if (m_currentRefreshRate >= 90)
        toggleRefreshRate();
    refreshTopProcesses();
    setStatus(QStringLiteral("已应用长续航方案（静谧模式 + 60Hz）"));
}

void SystemBackend::applyPerformancePreset()
{
    setPerformanceProfile(QStringLiteral("performance"));
    if (m_currentRefreshRate > 0 && m_currentRefreshRate < 90 && m_maxRefreshRate >= 90)
        toggleRefreshRate();
    refreshTopProcesses();
    setStatus(QStringLiteral("已应用高性能方案（极速模式 + 高刷）"));
}

void SystemBackend::launchCalculator()
{
    if (launchFirstAvailable(
            {QStringLiteral("kcalc"), QStringLiteral("qalculate-qt"),
             QStringLiteral("speedcrunch"), QStringLiteral("gnome-calculator"),
             QStringLiteral("galculator")},
            {},
            QStringLiteral("已打开计算器"),
            QString())) {
        return;
    }

    // Fallback to KDE Plasma's built-in KRunner calculator if no standalone app is installed
    QDBusInterface krunner(QStringLiteral("org.kde.krunner"),
                           QStringLiteral("/App"),
                           QStringLiteral("org.kde.krunner.App"),
                           QDBusConnection::sessionBus());
    if (krunner.isValid()) {
        QDBusMessage reply = krunner.call(QStringLiteral("query"), QStringLiteral("="));
        if (reply.type() != QDBusMessage::ErrorMessage)
            return;
    }

    setStatus(QStringLiteral("未检测到计算器，可执行 sudo pacman -S kcalc 安装"));
}

void SystemBackend::launchNotepad()
{
    launchFirstAvailable(
        {QStringLiteral("kwrite"), QStringLiteral("kate"),
         QStringLiteral("mousepad"), QStringLiteral("gedit")},
        {},
        QStringLiteral("已打开记事本"),
        QStringLiteral("未检测到文本编辑器（kwrite / kate）"));
}

void SystemBackend::launchScreenshot(bool delayed)
{
    const auto doLaunch = [this]() {
        launchFirstAvailable(
            {QStringLiteral("spectacle"), QStringLiteral("flameshot")},
            {QStringLiteral("-r")},
            QString(),
            QStringLiteral("未检测到截屏工具（spectacle）"));
    };

    if (delayed)
        QTimer::singleShot(220, this, doLaunch);
    else
        doLaunch();
}

void SystemBackend::launchTaskManager()
{
    launchFirstAvailable(
        {QStringLiteral("plasma-systemmonitor"), QStringLiteral("ksysguard"),
         QStringLiteral("gnome-system-monitor")},
        {},
        QStringLiteral("已打开系统监视器"),
        QStringLiteral("未检测到系统监视器（plasma-systemmonitor）"));
}

void SystemBackend::launchDisplayProjection()
{
    // Trigger KDE Plasma's native Display/Projection OSD (Meta+P) first
    QDBusInterface kscreen(QStringLiteral("org.kde.kglobalaccel"),
                           QStringLiteral("/component/kded6"),
                           QStringLiteral("org.kde.kglobalaccel.Component"),
                           QDBusConnection::sessionBus());
    if (kscreen.isValid()) {
        QDBusMessage reply = kscreen.call(QStringLiteral("invokeShortcut"), QStringLiteral("display"));
        if (reply.type() != QDBusMessage::ErrorMessage) {
            setStatus(QStringLiteral("已唤起系统投屏模式切换"));
            return;
        }
    }

    launchFirstAvailable(
        {QStringLiteral("systemsettings"), QStringLiteral("kcmshell6")},
        {QStringLiteral("kcm_kscreen")},
        QStringLiteral("已打开显示与投屏设置"),
        QStringLiteral("未检测到 KDE 显示设置"));
}

void SystemBackend::launchFileTransfer()
{
    launchFirstAvailable(
        {QStringLiteral("localsend_app"), QStringLiteral("localsend"),
         QStringLiteral("kdeconnect-app"), QStringLiteral("kdeconnect-settings")},
        {},
        QStringLiteral("已打开局域网互传"),
        QStringLiteral("未检测到 LocalSend / KDE Connect，可安装后一键互传"));
}

void SystemBackend::launchAssistant()
{
    QDBusInterface krunner(QStringLiteral("org.kde.krunner"),
                           QStringLiteral("/App"),
                           QStringLiteral("org.kde.krunner.App"),
                           QDBusConnection::sessionBus());
    if (krunner.isValid()) {
        QDBusMessage reply = krunner.call(QStringLiteral("display"));
        if (reply.type() != QDBusMessage::ErrorMessage)
            return;
    }

    launchFirstAvailable(
        {QStringLiteral("krunner")},
        {},
        QString(),
        QStringLiteral("未检测到 KRunner 快捷助手"));
}

void SystemBackend::copyDiagnosticReport()
{
    const QString report = QStringLiteral(
        "### Mi PC Manager for Linux 硬件诊断\n"
        "- **机型**: %1 (BIOS: %2)\n"
        "- **CPU**: %3\n"
        "- **内存**: %4 / %5 GiB (%6%)\n"
        "- **内核**: %7\n"
        "- **WMI 驱动**: %8\n"
        "- **性能模式**: %9 (EC Raw: %10)\n"
        "- **电池**: %11% (%12) | 健康度: %13% | 循环: %14 | 上限: %15% (%16)\n"
        "- **PD 充电器**: %17 W | 实时功耗: %18 W\n"
        "- **麦克风**: %19 (硬件灯自动联动: %20)\n"
        "- **键盘背光**: %21\n"
        "- **屏幕**: %22 %23 @ %24 Hz\n")
        .arg(m_productName, m_biosVersion, m_cpuModel,
             QString::number(m_memUsedGb, 'f', 1), QString::number(m_memTotalGb, 'f', 1),
             QString::number(m_memUsagePct),
             m_kernelVersion, m_wmiDriverName,
             m_performanceProfile, m_rawPerfMode.isEmpty() ? QStringLiteral("N/A") : m_rawPerfMode,
             QString::number(m_batteryCapacity), m_batteryStatus,
             QString::number(m_batterySoh),
             m_batteryCycleCount >= 0 ? (QString::number(m_batteryCycleCount) + QStringLiteral(" 次"))
                                      : QStringLiteral("固件未上报"),
             m_chargeLimit > 0 ? QString::number(m_chargeLimit) : QStringLiteral("N/A"),
             m_chargeType.isEmpty() ? QStringLiteral("N/A") : m_chargeType,
             m_chargerWattage >= 0 ? QString::number(m_chargerWattage) : QStringLiteral("N/A"),
             QString::number(m_batteryPowerW, 'f', 2),
             m_micMuted ? QStringLiteral("已静音") : QStringLiteral("开启"),
             m_micLedAutoSync ? QStringLiteral("xiaomi::micmute") : QStringLiteral("否"),
             m_kbdBacklightMode.isEmpty() ? QStringLiteral("N/A") : m_kbdBacklightMode,
             m_displayName, m_displayResolution, QString::number(m_currentRefreshRate));

    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(report);
        setStatus(QStringLiteral("已复制硬件诊断信息到剪贴板"));
    }
}

void SystemBackend::setBusy(bool b)
{
    if (m_busy == b)
        return;
    m_busy = b;
    emit busyChanged();
}

void SystemBackend::setStatus(const QString &msg)
{
    m_statusMessage = msg;
    emit statusMessageChanged();
}
