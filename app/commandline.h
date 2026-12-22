/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef COMMANDLINE_H
#define COMMANDLINE_H

// local
#include "apptypes.h"

// C++
#include <functional>

// Qt
#include <QCommandLineParser>
#include <QString>
#include <QStringList>

namespace Latte {
namespace CommandLine {

//! Registers every switch main() accepts, the hidden developer ones included. The same
//! table is what the tests parse against, so the spellings QML and C++ read as raw
//! strings (--graphics, --events-sink, -d, --debug-text ...) cannot drift from it.
void addOptions(QCommandLineParser &parser);

//! Prints `heading` and one indented line per name, or only `noneMessage` for an empty list.
void printAvailable(const QStringList &names, const QString &heading, const QString &noneMessage);

struct StartupChoice
{
    bool defaultLayout = false;
    QString layoutName;
    QString addViewTemplateName;
    int memoryUsage = -1;               //! -1: not set on the command line
};

//! What the choice may ask of the layouts on disk; injected so it runs without them.
struct LayoutStore
{
    std::function<bool(const QString &name)> layoutExists;
    std::function<QString(const QString &file, const QString &suggestedName)> importLayout;
    std::function<QStringList()> viewTemplates;
    std::function<QString()> emptyLayoutTemplatePath;
};

enum class StartupFailure
{
    None,
    LayoutMissing,
    ImportFailed
};

//! Before the instance lock: --default-layout / --layout.
StartupFailure chooseLayout(const QCommandLineParser &parser, const LayoutStore &store, StartupChoice &choice);

//! After the lock is ours: --import-layout, --multiple/--single, --add-dock. Importing a
//! layout file earlier would touch the user's layouts from a process that may only hand
//! the request to the running instance.
StartupFailure resolveImports(const QCommandLineParser &parser, const LayoutStore &store, StartupChoice &choice);

}
}

#endif
