/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LATTETESTS_XDGSANDBOX_H
#define LATTETESTS_XDGSANDBOX_H

// The one place a test redirects the writable XDG dirs. Bringing up a real Latte::Corona opens
// and writes rc files under the config location, and a real applet has a config group that
// libplasma writes to when it goes away; without a redirect that is the developer's own
// ~/.config.
//
// This moves the *writable* config and data dirs only. The rest of the search
// paths -- ~/.config/kdedefaults, /etc/xdg and XDG_DATA_DIRS -- are untouched,
// so reads still see host settings. It is not host isolation. The data dir moves
// because Latte resolves packages through it: a shell package installed under
// ~/.local/share would otherwise shadow the staged one.
//
// QStandardPaths::setTestModeEnabled() is deliberately not used: it overrides
// XDG_CONFIG_HOME, so it would silently redirect the tests that pick their own
// config root, and it writes to one ~/.qttest shared by every Qt test binary on
// the machine, which survives between runs.

#include <QByteArray>
#include <QDir>
#include <QString>
#include <QTemporaryDir>

class XdgSandbox
{
public:
    //! Call before the application object exists. Returns false rather than
    //! asserting so the caller can QVERIFY it.
    bool arm()
    {
        return m_dir.isValid()
               && QDir().mkpath(configHome())
               && QDir().mkpath(dataHome())
               && qputenv("XDG_CONFIG_HOME", configHome().toLocal8Bit())
               && qputenv("XDG_DATA_HOME", dataHome().toLocal8Bit());
    }

    //! The sandbox root. Neither XDG dir is the root, so a test can keep its own files here.
    QString path() const { return m_dir.path(); }
    QString configHome() const { return m_dir.path() + QStringLiteral("/config"); }
    QString dataHome() const { return m_dir.path() + QStringLiteral("/data"); }

private:
    QTemporaryDir m_dir;
};

#endif
