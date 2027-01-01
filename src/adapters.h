// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#ifndef ADAPTERS_H
#define ADAPTERS_H

#include <QString>
#include <QVariantList>

/**
 * Read-only snapshot of the machine used by the adapter registry.
 */
struct AdapterContext {
    QString sysVendor;
    QString productName;
    QString boardName;
    QString kernelRelease;
    QString activeDriver;
    bool secureBoot = false;
    bool hasChargeTypes = false;
    bool hasMaxPower = false;
};

/**
 * Registry of hardware adapters.
 *
 * Hardware adapters are not built into the application. They are packages
 * installed under /usr/lib/mi-pc-manager/adapters/<id>/ (each with an
 * adapter.json, a page.qml and optionally a driver module). Only the generic
 * fallback adapter is built in.
 *
 * A MIPC_DEV_ADAPTER_DIR environment variable can add one development
 * directory for UI-only testing; packages loaded from it are marked as not
 * system-installed and can never request kernel injection.
 */
class AdapterRegistry
{
public:
    static QVariantList detect(const AdapterContext &ctx, const QString &selectedId);
    static QString defaultSelection(const AdapterContext &ctx);
    static bool isValidId(const QString &id);
    static QString adapterName(const QString &id);

    // Which adapter currently owns the kernel driver (empty if none).
    static QString activeAdapterId(const AdapterContext &ctx);
};

#endif // ADAPTERS_H
