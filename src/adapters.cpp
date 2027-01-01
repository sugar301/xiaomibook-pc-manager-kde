// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "adapters.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

namespace {

constexpr auto kSystemAdapterRoot = "/usr/lib/mi-pc-manager/adapters";
constexpr auto kSystemModuleRoot = "/usr/lib/mi-pc-manager/modules";
constexpr auto kLocalModuleRoot = "/usr/local/lib/mi-pc-manager/modules";

struct AdapterDescriptor {
    QString id;
    QString name;
    QString summary;
    QString driverName;
    QString moduleName;
    QStringList vendorTokens;
    QStringList dmiTokens;
    QStringList capabilities;
    bool needsKernel = false;
    bool recommended = false;
    bool generic = false;
    bool fromSystemRoot = false;
    QString pageFile;
};

struct ModuleInfo {
    bool installed = false;
    bool trusted = false;
    bool kernelMatch = false;
    bool signedModule = false;
    bool valid = false;
    QString path;
    QString detail;
};

QStringList adapterRoots()
{
    QStringList roots;
    roots << QString::fromLatin1(kSystemAdapterRoot);

    // Development hook: packages placed here are loaded for UI testing but
    // are never treated as system-installed and cannot request kernel
    // injection. Production adapters come from the root-owned directory.
    const QString devRoot = qEnvironmentVariable("MIPC_DEV_ADAPTER_DIR");
    if (!devRoot.isEmpty())
        roots << devRoot;

    return roots;
}

QString findModulePath(const QString &id)
{
    if (id.isEmpty() || id.contains(QLatin1Char('/')) || id.contains(QStringLiteral("..")))
        return {};

    const QString fileName = id + QStringLiteral(".ko");
    const QStringList roots = {QString::fromLatin1(kSystemModuleRoot),
                               QString::fromLatin1(kLocalModuleRoot)};
    for (const QString &root : roots) {
        const QString path = root + QLatin1Char('/') + fileName;
        if (QFileInfo::exists(path))
            return path;
    }
    return {};
}

bool readStringArray(const QJsonValue &value, QStringList *out, bool required)
{
    if (value.isUndefined() || value.isNull())
        return !required;
    if (!value.isArray())
        return false;
    for (const QJsonValue &entry : value.toArray()) {
        if (!entry.isString())
            return false;
        out->append(entry.toString());
    }
    return required ? !out->isEmpty() : true;
}

AdapterDescriptor makeGeneric()
{
    AdapterDescriptor d;
    d.id = QStringLiteral("generic");
    d.name = QStringLiteral("通用 Linux（无需内核控制）");
    d.summary = QStringLiteral("不加载任何内核模块，只使用 PPD、sysfs、PipeWire 等标准接口");
    d.capabilities = {QStringLiteral("std-profiles"), QStringLiteral("std-battery"),
                      QStringLiteral("std-mic"), QStringLiteral("std-display")};
    d.generic = true;
    d.fromSystemRoot = true;
    return d;
}

QList<AdapterDescriptor> loadDescriptors()
{
    QList<AdapterDescriptor> out;
    QSet<QString> seen;
    static const QRegularExpression idRe(QStringLiteral("^[a-z0-9][a-z0-9-]{0,63}$"));

    for (const QString &root : adapterRoots()) {
        QDir rootDir(root);
        if (!rootDir.exists())
            continue;

        const bool systemRoot = (root == QString::fromLatin1(kSystemAdapterRoot));
        const QStringList entries =
            rootDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &entry : entries) {
            const QString packageDir = rootDir.absoluteFilePath(entry);
            QFile manifest(packageDir + QStringLiteral("/adapter.json"));
            if (!manifest.open(QIODevice::ReadOnly | QIODevice::Text))
                continue;

            QJsonParseError error;
            const QJsonDocument doc = QJsonDocument::fromJson(manifest.readAll(), &error);
            if (error.error != QJsonParseError::NoError || !doc.isObject())
                continue;
            const QJsonObject obj = doc.object();

            AdapterDescriptor d;
            d.id = obj.value(QStringLiteral("id")).toString().trimmed();
            if (!idRe.match(d.id).hasMatch() || seen.contains(d.id))
                continue;

            d.name = obj.value(QStringLiteral("name")).toString(d.id);
            d.summary = obj.value(QStringLiteral("summary")).toString();
            if (!readStringArray(obj.value(QStringLiteral("vendor_tokens")),
                                 &d.vendorTokens, true))
                continue;
            if (!readStringArray(obj.value(QStringLiteral("dmi_tokens")),
                                 &d.dmiTokens, true))
                continue;
            if (!readStringArray(obj.value(QStringLiteral("capabilities")),
                                 &d.capabilities, false))
                continue;

            d.needsKernel = obj.value(QStringLiteral("needs_kernel_control")).toBool(false);
            d.driverName = obj.value(QStringLiteral("driver_name")).toString();
            d.moduleName = obj.value(QStringLiteral("module_name")).toString();
            d.recommended = obj.value(QStringLiteral("recommended")).toBool(false);

            if (d.needsKernel &&
                (d.driverName.isEmpty() || d.moduleName.isEmpty()))
                continue;

            const QString pagePath = packageDir + QStringLiteral("/page.qml");
            if (QFileInfo::exists(pagePath))
                d.pageFile = pagePath;

            d.fromSystemRoot = systemRoot;
            d.generic = false;
            seen.insert(d.id);
            out.append(d);
        }
    }

    out.append(makeGeneric());
    return out;
}

bool descriptorMatchesDmi(const AdapterDescriptor &d, const AdapterContext &ctx)
{
    if (d.generic)
        return true;

    const QString vendor = ctx.sysVendor.toLower();
    bool vendorOk = false;
    for (const QString &token : d.vendorTokens) {
        if (vendor.contains(token.toLower())) {
            vendorOk = true;
            break;
        }
    }
    if (!vendorOk)
        return false;

    const QString haystack =
        (ctx.productName + QLatin1Char(' ') + ctx.boardName).toLower();
    for (const QString &token : d.dmiTokens) {
        if (haystack.contains(token.toLower()))
            return true;
    }
    return false;
}

bool descriptorActive(const AdapterDescriptor &d, const AdapterContext &ctx)
{
    if (d.generic || !d.needsKernel || d.driverName.isEmpty())
        return false;
    return ctx.activeDriver == d.driverName;
}

bool pathChainRootTrusted(const QString &filePath)
{
    QString dir = QFileInfo(filePath).absolutePath();
    while (!dir.isEmpty()) {
        const QFileInfo info(dir);
        if (info.exists()) {
            if (!info.isDir() || info.ownerId() != 0)
                return false;
            const QFile::Permissions perms = info.permissions();
            if (perms & (QFileDevice::WriteGroup | QFileDevice::WriteOther))
                return false;
        }
        const QString parent = info.absolutePath();
        if (parent == dir)
            break;
        dir = parent;
    }
    return true;
}

ModuleInfo inspectModule(const QString &path, const AdapterContext &ctx)
{
    ModuleInfo info;
    info.path = path;
    if (path.isEmpty()) {
        info.detail = QStringLiteral("模块未安装（需要导入带驱动的适配器包）");
        return info;
    }

    const QFileInfo fi(path);
    info.installed = fi.exists() && fi.isFile();
    if (!info.installed) {
        info.detail = QStringLiteral("模块未安装：%1").arg(path);
        return info;
    }

    const QFile::Permissions perms = fi.permissions();
    info.trusted = !fi.isSymLink() && fi.ownerId() == 0 &&
                   !(perms & (QFileDevice::WriteGroup | QFileDevice::WriteOther)) &&
                   pathChainRootTrusted(path);

    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray bytes = file.readAll();
        info.kernelMatch =
            bytes.contains("vermagic=" + ctx.kernelRelease.toLatin1() + " ");
        info.signedModule = bytes.contains("~Module signature appended~");
    }

    info.valid = info.trusted && info.kernelMatch &&
                 (!ctx.secureBoot || info.signedModule);

    if (!info.trusted)
        info.detail = QStringLiteral("模块或所在目录不安全：必须由 root 所有且普通用户不可写");
    else if (!info.kernelMatch)
        info.detail = QStringLiteral("模块 vermagic 与当前内核不一致，需要重新导入适配器包");
    else if (ctx.secureBoot && !info.signedModule)
        info.detail = QStringLiteral("Secure Boot 已开启，但模块未签名");
    else
        info.detail = QStringLiteral("模块就绪");
    return info;
}

QString capabilityLabel(const QString &key)
{
    if (key == QStringLiteral("charge-types"))
        return QStringLiteral("充电上限 80% / 100%（charge_types）");
    if (key == QStringLiteral("charge-threshold"))
        return QStringLiteral("充电上限 40–100% 七档");
    if (key == QStringLiteral("max-power"))
        return QStringLiteral("平台档位 max-power");
    if (key == QStringLiteral("battery-soh"))
        return QStringLiteral("电池健康度 SOH（WMI）");
    if (key == QStringLiteral("charger-wattage"))
        return QStringLiteral("PD 充电器功率");
    if (key == QStringLiteral("charger-high-power"))
        return QStringLiteral("适配器高功率档位（≥100W 指示）");
    if (key == QStringLiteral("raw-perf"))
        return QStringLiteral("原始性能模式读数");
    if (key == QStringLiteral("mic-led"))
        return QStringLiteral("麦克风静音指示灯");
    if (key == QStringLiteral("kbd-backlight"))
        return QStringLiteral("键盘背光模式");
    if (key == QStringLiteral("std-profiles"))
        return QStringLiteral("标准性能模式（PowerProfiles）");
    if (key == QStringLiteral("std-battery"))
        return QStringLiteral("电量 / 状态 / 健康度回退");
    if (key == QStringLiteral("std-mic"))
        return QStringLiteral("麦克风静音（PipeWire）");
    if (key == QStringLiteral("std-display"))
        return QStringLiteral("屏幕刷新率（kscreen）");
    return key;
}

QString chooseDefault(const QList<AdapterDescriptor> &descs,
                      const AdapterContext &ctx)
{
    for (const AdapterDescriptor &d : descs) {
        if (!d.generic && d.needsKernel && d.recommended &&
            descriptorMatchesDmi(d, ctx))
            return d.id;
    }
    for (const AdapterDescriptor &d : descs) {
        if (!d.generic && d.needsKernel && descriptorMatchesDmi(d, ctx))
            return d.id;
    }
    for (const AdapterDescriptor &d : descs) {
        if (!d.generic && descriptorMatchesDmi(d, ctx))
            return d.id;
    }
    return QStringLiteral("generic");
}

} // namespace

bool AdapterRegistry::isValidId(const QString &id)
{
    for (const AdapterDescriptor &d : loadDescriptors()) {
        if (d.id == id)
            return true;
    }
    return false;
}

QString AdapterRegistry::adapterName(const QString &id)
{
    for (const AdapterDescriptor &d : loadDescriptors()) {
        if (d.id == id)
            return d.name;
    }
    return {};
}

QString AdapterRegistry::defaultSelection(const AdapterContext &ctx)
{
    return chooseDefault(loadDescriptors(), ctx);
}

QString AdapterRegistry::activeAdapterId(const AdapterContext &ctx)
{
    for (const AdapterDescriptor &d : loadDescriptors()) {
        if (!d.generic && descriptorActive(d, ctx))
            return d.id;
    }
    return {};
}

QVariantList AdapterRegistry::detect(const AdapterContext &ctx, const QString &selectedId)
{
    const QList<AdapterDescriptor> descs = loadDescriptors();
    bool anyMatchedKernel = false;
    bool anyKernelActive = false;
    for (const AdapterDescriptor &d : descs) {
        if (d.generic)
            continue;
        if (d.needsKernel && descriptorMatchesDmi(d, ctx))
            anyMatchedKernel = true;
        if (descriptorActive(d, ctx))
            anyKernelActive = true;
    }

    const QString selected = selectedId.isEmpty()
                                 ? chooseDefault(descs, ctx)
                                 : selectedId;

    QVariantList out;
    for (const AdapterDescriptor &d : descs) {
        const bool matched = descriptorMatchesDmi(d, ctx);
        const bool active = d.generic ? !anyKernelActive : descriptorActive(d, ctx);
        const ModuleInfo module = d.needsKernel
            ? inspectModule(findModulePath(d.id), ctx)
            : ModuleInfo{};

        QVariantMap adapter;
        adapter[QStringLiteral("id")] = d.id;
        adapter[QStringLiteral("name")] = d.name;
        adapter[QStringLiteral("summary")] = d.summary;
        adapter[QStringLiteral("generic")] = d.generic;
        adapter[QStringLiteral("matched")] = matched;
        adapter[QStringLiteral("selected")] = (d.id == selected);
        adapter[QStringLiteral("active")] = active;
        adapter[QStringLiteral("recommended")] =
            d.generic ? !anyMatchedKernel : (d.recommended && matched);
        adapter[QStringLiteral("needsKernel")] = d.needsKernel;
        adapter[QStringLiteral("moduleName")] = d.moduleName;
        adapter[QStringLiteral("moduleFile")] = module.installed
            ? module.path
            : QString();
        adapter[QStringLiteral("moduleInstalled")] = module.installed;
        adapter[QStringLiteral("moduleTrusted")] = module.trusted;
        adapter[QStringLiteral("moduleKernelMatch")] = module.kernelMatch;
        adapter[QStringLiteral("moduleSigned")] = module.signedModule;
        adapter[QStringLiteral("moduleValid")] = module.valid;
        adapter[QStringLiteral("moduleDetail")] =
            d.needsKernel ? module.detail : QStringLiteral("无需内核模块");
        adapter[QStringLiteral("canLock")] =
            d.needsKernel && matched && d.fromSystemRoot && module.valid;
        adapter[QStringLiteral("fromSystemRoot")] = d.fromSystemRoot;
        adapter[QStringLiteral("pageUrl")] = d.pageFile.isEmpty()
            ? QString()
            : QUrl::fromLocalFile(d.pageFile).toString();

        QString stateKey;
        QString stateLabel;
        if (d.generic) {
            stateKey = QStringLiteral("generic");
            stateLabel = QStringLiteral("标准模式");
        } else if (!matched) {
            stateKey = QStringLiteral("incompatible");
            stateLabel = QStringLiteral("不兼容当前机型");
        } else if (active) {
            stateKey = QStringLiteral("active");
            stateLabel = QStringLiteral("已锁定");
        } else if (!d.needsKernel) {
            stateKey = QStringLiteral("no-kernel");
            stateLabel = QStringLiteral("无需内核控制");
        } else if (!module.installed) {
            stateKey = QStringLiteral("needs-module");
            stateLabel = QStringLiteral("需导入驱动包");
        } else if (module.valid) {
            stateKey = QStringLiteral("ready");
            stateLabel = QStringLiteral("可启用");
        } else {
            stateKey = QStringLiteral("needs-fix");
            stateLabel = QStringLiteral("模块需要修复");
        }
        adapter[QStringLiteral("stateKey")] = stateKey;
        adapter[QStringLiteral("stateLabel")] = stateLabel;

        QVariantList caps;
        for (const QString &key : d.capabilities) {
            QString capState = QStringLiteral("ready");
            if (!d.generic) {
                if (!matched)
                    capState = QStringLiteral("unavailable");
                else if (d.needsKernel && !active)
                    capState = QStringLiteral("lock");
            }
            QVariantMap cap;
            cap[QStringLiteral("key")] = key;
            cap[QStringLiteral("name")] = capabilityLabel(key);
            cap[QStringLiteral("state")] = capState;
            caps.append(cap);
        }
        adapter[QStringLiteral("capabilities")] = caps;
        out.append(adapter);
    }
    return out;
}
