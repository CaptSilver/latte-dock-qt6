/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LATTETESTS_APPLETITEMFIXTURE_H
#define LATTETESTS_APPLETITEMFIXTURE_H

// A PlasmaQuick::AppletQuickItem only gets its Plasma::Applet from
// AppletQuickItem::itemForApplet(), which instantiates the applet package's main
// script. One built with `new` or on the stack has applet() == nullptr, which
// the dock never sees and libplasma does not tolerate: before 6.6 the item's
// destructor writes the applet's PreloadWeight through that pointer.
//
// This writes a one-file applet package into a temp dir and builds items from
// it the way the dock does, so a test gets an item with a live applet without
// depending on any widget being installed.
//
// Two constraints on this fixture, both because the applet has no containment:
//  - main.qml has to stay a bare PlasmoidItem with no fullRepresentation.
//    AppletQuickItem::init() dereferences containment() unguarded once a
//    fullRepresentation exists, which crashes inside libplasma.
//  - If main.qml fails to load (a missing QML module, a typo), itemForApplet()
//    crashes in its error path, which asks the containment for its corona,
//    instead of returning null for QVERIFY(host.item()) to catch. Do not add a
//    "compile main.qml first" check to get a readable failure: before libplasma
//    6.5 the org.kde.plasma.plasmoid module is only registered inside the first
//    itemForApplet() call, so the check would fail on those versions.

#include <KPackage/Package>
#include <KPackage/PackageLoader>

#include <Plasma/Applet>
#include <PlasmaQuick/AppletQuickItem>

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QPointer>
#include <QString>
#include <QTemporaryDir>
#include <QVariant>

#include <memory>

class AppletItemSandbox
{
public:
    //! Call before the application object exists. Besides staging the package it
    //! moves the writable config and data dirs: a real applet has a config group,
    //! and libplasma writes to it when the item goes away. Data moves with config
    //! so nothing installed under the developer's home can shadow the package.
    bool arm()
    {
        if (!m_dir.isValid()) {
            return false;
        }

        const QString ui = packagePath() + QStringLiteral("/contents/ui");

        return QDir().mkpath(ui)
               && QDir().mkpath(m_dir.path() + QStringLiteral("/config"))
               && QDir().mkpath(m_dir.path() + QStringLiteral("/data"))
               && write(packagePath() + QStringLiteral("/metadata.json"),
                        "{\n"
                        "    \"KPackageStructure\": \"Plasma/Applet\",\n"
                        "    \"KPlugin\": { \"Id\": \"org.kde.latte.testapplet\", \"Name\": \"Latte test applet\" },\n"
                        "    \"X-Plasma-API-Minimum-Version\": \"6.0\"\n"
                        "}\n")
               && write(ui + QStringLiteral("/main.qml"),
                        "import org.kde.plasma.plasmoid\n"
                        "PlasmoidItem {}\n")
               && qputenv("XDG_CONFIG_HOME", (m_dir.path() + QStringLiteral("/config")).toUtf8())
               && qputenv("XDG_DATA_HOME", (m_dir.path() + QStringLiteral("/data")).toUtf8());
    }

    QString path() const
    {
        return m_dir.path();
    }

    QString packagePath() const
    {
        return m_dir.path() + QStringLiteral("/org.kde.latte.testapplet");
    }

private:
    static bool write(const QString &path, const QByteArray &content)
    {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    }

    QTemporaryDir m_dir;
};

//! An applet and the graphic item libplasma built for it. The applet owns the
//! item on every libplasma, so only the applet is ever deleted here; deleting
//! the item directly is a double free before 6.8.
class HostedAppletItem
{
public:
    explicit HostedAppletItem(const AppletItemSandbox &sandbox)
    {
        const KPackage::Package package = KPackage::PackageLoader::self()->loadPackage(QStringLiteral("Plasma/Applet"), sandbox.packagePath());

        if (!package.isValid()) {
            return;
        }

        m_applet.reset(new Plasma::Applet(nullptr, package.metadata(), {QVariant::fromValue(package)}));
        m_item = PlasmaQuick::AppletQuickItem::itemForApplet(m_applet.get());
    }

    //! Null when the package did not load or its main script did not yield an item.
    PlasmaQuick::AppletQuickItem *item() const
    {
        return m_item;
    }

    Plasma::Applet *applet() const
    {
        return m_applet.get();
    }

    //! What removing the widget for real does: the applet dies and takes its item along.
    void destroy()
    {
        m_applet.reset();
    }

private:
    std::unique_ptr<Plasma::Applet> m_applet;
    QPointer<PlasmaQuick::AppletQuickItem> m_item;
};

#endif
