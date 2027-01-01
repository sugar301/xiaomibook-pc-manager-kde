// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#ifndef SYSTEMBACKEND_H
#define SYSTEMBACKEND_H

#include <QObject>
#include <QSocketNotifier>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <functional>

class SystemBackend : public QObject
{
    Q_OBJECT

    // Static device & user metadata
    Q_PROPERTY(QString productName READ productName CONSTANT)
    Q_PROPERTY(QString sysVendor READ sysVendor CONSTANT)
    Q_PROPERTY(QString boardName READ boardName CONSTANT)
    Q_PROPERTY(QString biosVersion READ biosVersion CONSTANT)
    Q_PROPERTY(QString kernelVersion READ kernelVersion CONSTANT)
    Q_PROPERTY(QString cpuModel READ cpuModel CONSTANT)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
    Q_PROPERTY(QString userAvatarPath READ userAvatarPath CONSTANT)
    Q_PROPERTY(bool secureBootEnabled READ secureBootEnabled CONSTANT)
    Q_PROPERTY(QString wmiDriverName READ wmiDriverName NOTIFY dataChanged)

    // Battery & power
    Q_PROPERTY(int batteryCapacity READ batteryCapacity NOTIFY dataChanged)
    Q_PROPERTY(QString batteryStatus READ batteryStatus NOTIFY dataChanged)
    Q_PROPERTY(bool acOnline READ acOnline NOTIFY dataChanged)
    Q_PROPERTY(double batteryPowerW READ batteryPowerW NOTIFY dataChanged)
    Q_PROPERTY(int batteryCycleCount READ batteryCycleCount NOTIFY dataChanged)
    Q_PROPERTY(double batteryDesignWh READ batteryDesignWh NOTIFY dataChanged)
    Q_PROPERTY(double batteryFullWh READ batteryFullWh NOTIFY dataChanged)
    Q_PROPERTY(int batterySoh READ batterySoh NOTIFY dataChanged)
    Q_PROPERTY(int chargeLimit READ chargeLimit NOTIFY dataChanged)
    Q_PROPERTY(bool chargeLimitSupported READ chargeLimitSupported NOTIFY dataChanged)
    Q_PROPERTY(QString chargeLimitMode READ chargeLimitMode NOTIFY dataChanged)
    Q_PROPERTY(QString chargeType READ chargeType NOTIFY dataChanged)
    Q_PROPERTY(int chargerWattage READ chargerWattage NOTIFY dataChanged)
    Q_PROPERTY(int chargerHighPower READ chargerHighPower NOTIFY dataChanged)

    // Performance, thermals, memory & process optimizer
    Q_PROPERTY(QString performanceProfile READ performanceProfile NOTIFY dataChanged)
    Q_PROPERTY(QString rawPerfMode READ rawPerfMode NOTIFY dataChanged)
    Q_PROPERTY(double cpuTempC READ cpuTempC NOTIFY dataChanged)
    Q_PROPERTY(double cpuFreqGhz READ cpuFreqGhz NOTIFY dataChanged)
    Q_PROPERTY(double memUsedGb READ memUsedGb NOTIFY dataChanged)
    Q_PROPERTY(double memTotalGb READ memTotalGb NOTIFY dataChanged)
    Q_PROPERTY(int memUsagePct READ memUsagePct NOTIFY dataChanged)
    Q_PROPERTY(QVariantList topProcesses READ topProcesses NOTIFY processesChanged)

    // Hardware & display
    Q_PROPERTY(bool micMuted READ micMuted NOTIFY dataChanged)
    Q_PROPERTY(bool micControlAvailable READ micControlAvailable NOTIFY dataChanged)
    Q_PROPERTY(int micMuteLed READ micMuteLed NOTIFY dataChanged)
    Q_PROPERTY(bool micLedAutoSync READ micLedAutoSync NOTIFY dataChanged)
    Q_PROPERTY(QString kbdBacklightMode READ kbdBacklightMode NOTIFY dataChanged)
    Q_PROPERTY(bool kbdBacklightSupported READ kbdBacklightSupported NOTIFY dataChanged)
    Q_PROPERTY(QString displayName READ displayName NOTIFY displayChanged)
    Q_PROPERTY(QString displayResolution READ displayResolution NOTIFY displayChanged)
    Q_PROPERTY(int currentRefreshRate READ currentRefreshRate NOTIFY displayChanged)
    Q_PROPERTY(int maxRefreshRate READ maxRefreshRate NOTIFY displayChanged)
    Q_PROPERTY(bool highRefreshActive READ highRefreshActive NOTIFY displayChanged)
    Q_PROPERTY(QVariantList refreshModes READ refreshModes NOTIFY displayChanged)

    // Adapter / kernel control (unprivileged, read-only view)
    Q_PROPERTY(QVariantList adapters READ adapters NOTIFY adaptersChanged)
    Q_PROPERTY(QString selectedAdapterId READ selectedAdapterId NOTIFY adaptersChanged)
    Q_PROPERTY(QString activeAdapterId READ activeAdapterId NOTIFY adaptersChanged)
    Q_PROPERTY(QString kernelControlState READ kernelControlState NOTIFY adaptersChanged)
    Q_PROPERTY(bool helperAvailable READ helperAvailable NOTIFY adaptersChanged)

    // UI state
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

public:
    explicit SystemBackend(QObject *parent = nullptr);
    ~SystemBackend() override;

    QString productName() const { return m_productName; }
    QString sysVendor() const { return m_sysVendor; }
    QString boardName() const { return m_boardName; }
    QString biosVersion() const { return m_biosVersion; }
    QString kernelVersion() const { return m_kernelVersion; }
    QString cpuModel() const { return m_cpuModel; }
    QString userName() const { return m_userName; }
    QString hostName() const { return m_hostName; }
    QString userAvatarPath() const { return m_userAvatarPath; }
    bool secureBootEnabled() const { return m_secureBoot; }
    QString wmiDriverName() const { return m_wmiDriverName; }

    int batteryCapacity() const { return m_batteryCapacity; }
    QString batteryStatus() const { return m_batteryStatus; }
    bool acOnline() const { return m_acOnline; }
    double batteryPowerW() const { return m_batteryPowerW; }
    int batteryCycleCount() const { return m_batteryCycleCount; }
    double batteryDesignWh() const { return m_batteryDesignWh; }
    double batteryFullWh() const { return m_batteryFullWh; }
    int batterySoh() const { return m_batterySoh; }
    int chargeLimit() const { return m_chargeLimit; }
    bool chargeLimitSupported() const { return !m_chargeLimitMode.isEmpty(); }
    QString chargeLimitMode() const { return m_chargeLimitMode; }
    QString chargeType() const { return m_chargeType; }
    int chargerWattage() const { return m_chargerWattage; }
    int chargerHighPower() const { return m_chargerHighPower; }

    QString performanceProfile() const { return m_performanceProfile; }
    QString rawPerfMode() const { return m_rawPerfMode; }
    double cpuTempC() const { return m_cpuTempC; }
    double cpuFreqGhz() const { return m_cpuFreqGhz; }
    double memUsedGb() const { return m_memUsedGb; }
    double memTotalGb() const { return m_memTotalGb; }
    int memUsagePct() const { return m_memUsagePct; }
    QVariantList topProcesses() const { return m_topProcesses; }

    bool micMuted() const { return m_micMuted; }
    bool micControlAvailable() const { return m_micControlAvailable; }
    int micMuteLed() const { return m_micMuteLed; }
    bool micLedAutoSync() const { return m_micLedAutoSync; }
    QString kbdBacklightMode() const { return m_kbdBacklightMode; }
    bool kbdBacklightSupported() const { return !m_kbdBacklightMode.isEmpty(); }
    QString displayName() const { return m_displayName; }
    QString displayResolution() const { return m_displayResolution; }
    int currentRefreshRate() const { return m_currentRefreshRate; }
    int maxRefreshRate() const { return m_maxRefreshRate; }
    bool highRefreshActive() const { return m_currentRefreshRate >= 90; }
    QVariantList refreshModes() const { return m_refreshModes; }

    QVariantList adapters() const { return m_adapters; }
    QString selectedAdapterId() const { return m_selectedAdapterId; }
    QString activeAdapterId() const { return m_activeAdapterId; }
    QString kernelControlState() const;
    bool helperAvailable() const { return m_helperAvailable; }

    bool busy() const { return m_busy; }
    QString statusMessage() const { return m_statusMessage; }

    Q_INVOKABLE void refreshNow();
    Q_INVOKABLE void refreshDisplay();
    Q_INVOKABLE void refreshTopProcesses();
    Q_INVOKABLE void setPerformanceProfile(const QString &profile);
    Q_INVOKABLE void cyclePerformanceProfile();
    Q_INVOKABLE void setChargeLimit(int percent);
    Q_INVOKABLE void toggleChargeProtection();
    Q_INVOKABLE void setMicMuted(bool muted);
    Q_INVOKABLE void setRefreshRate(const QString &modeId);
    Q_INVOKABLE void toggleRefreshRate();
    Q_INVOKABLE void applyPowerSavePreset();
    Q_INVOKABLE void applyPerformancePreset();
    Q_INVOKABLE void refreshAdapters();
    Q_INVOKABLE void selectAdapter(const QString &id);
    Q_INVOKABLE void enableAdapter();
    Q_INVOKABLE void disableAdapter();
    Q_INVOKABLE void importAdapterPackage(const QUrl &fileUrl);

    // Quick desktop tool launchers (unprivileged)
    Q_INVOKABLE void launchCalculator();
    Q_INVOKABLE void launchNotepad();
    Q_INVOKABLE void launchScreenshot(bool delayed = false);
    Q_INVOKABLE void launchTaskManager();
    Q_INVOKABLE void launchDisplayProjection();
    Q_INVOKABLE void launchFileTransfer();
    Q_INVOKABLE void launchAssistant();
    Q_INVOKABLE void copyDiagnosticReport();

signals:
    void dataChanged();
    void displayChanged();
    void processesChanged();
    void busyChanged();
    void statusMessageChanged();
    void adaptersChanged();

private:
    static QString readTextFile(const QString &path);
    static QString findFirstExecutable(const QStringList &names);
    bool launchFirstAvailable(const QStringList &candidates,
                              const QStringList &args,
                              const QString &okMsg,
                              const QString &missingMsg);
    QString findBatteryPath() const;
    QString findCoreTempPath() const;
    QString findHelperPath() const;
    static bool detectSecureBoot();
    static QString detectActiveDriver();
    static bool isRootOwnedHelper(const QString &path);
    QString readPowerProfileDBus() const;
    void refreshMemoryInfo();
    void refreshMicState();
    void setupKbdBacklightWatcher();
    void closeKbdBacklightWatcher();
    void onKbdBacklightNotified();
    void showKdeTextOsd(const QString &icon, const QString &text);
    void runHelper(const QStringList &args, const QString &okMsg, const QString &failMsg,
                   const std::function<void()> &onDone = {});
    void setBusy(bool b);
    void setStatus(const QString &msg);
    void loadStaticInfo();

    QTimer m_pollTimer;
    QString m_batteryPath;
    QString m_coreTempPath;
    QString m_wmiPath;

    QString m_productName;
    QString m_sysVendor;
    QString m_boardName;
    QString m_biosVersion;
    QString m_kernelVersion;
    QString m_cpuModel;
    QString m_userName;
    QString m_hostName;
    QString m_userAvatarPath;
    QString m_wmiDriverName;
    bool m_secureBoot = false;

    int m_batteryCapacity = 0;
    QString m_batteryStatus = QStringLiteral("Unknown");
    bool m_acOnline = false;
    double m_batteryPowerW = 0.0;
    int m_batteryCycleCount = -1;
    double m_batteryDesignWh = 0.0;
    double m_batteryFullWh = 0.0;
    int m_batterySoh = 0;
    int m_chargeLimit = -1;
    QString m_chargeType;
    QString m_chargeLimitMode;
    int m_chargerWattage = -1;
    int m_chargerHighPower = -1;

    QString m_performanceProfile = QStringLiteral("balanced");
    QString m_rawPerfMode;
    double m_cpuTempC = 0.0;
    double m_cpuFreqGhz = 0.0;
    double m_memUsedGb = 0.0;
    double m_memTotalGb = 0.0;
    int m_memUsagePct = 0;
    QVariantList m_topProcesses;

    bool m_micMuted = false;
    bool m_micControlAvailable = false;
    int m_micMuteLed = -1;
    bool m_micLedAutoSync = false;
    QString m_kbdBacklightMode;
    int m_kbdBlFd = -1;
    QSocketNotifier *m_kbdBlNotifier = nullptr;
    QString m_displayName;
    QString m_displayResolution;
    int m_currentRefreshRate = 0;
    int m_maxRefreshRate = 0;
    QVariantList m_refreshModes;

    QVariantList m_adapters;
    QString m_selectedAdapterId;
    QString m_activeAdapterId;
    bool m_helperAvailable = false;

    bool m_busy = false;
    QString m_statusMessage;
};

#endif // SYSTEMBACKEND_H
