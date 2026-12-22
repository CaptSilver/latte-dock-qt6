/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The command line table, the --available-* printer and the startup layout choice
// that main() used to carry inline. main() cannot be linked into a test, so these
// live in commandline.cpp.

#include "commandline.h"

#include <KLocalizedString>

#include <QCommandLineParser>
#include <QtTest>

namespace {

struct FakeStore
{
    QStringList knownLayouts{QStringLiteral("Known")};
    QStringList templates{QStringLiteral("T")};
    QString importResult = QStringLiteral("Imported");
    QString emptyTemplatePath = QStringLiteral("/empty/template");

    QStringList existsCalls;
    QList<QPair<QString, QString>> importCalls;
    int viewTemplatesCalls = 0;
    int emptyPathCalls = 0;

    Latte::CommandLine::LayoutStore store()
    {
        Latte::CommandLine::LayoutStore s;
        s.layoutExists = [this](const QString &name) {
            existsCalls << name;
            return knownLayouts.contains(name);
        };
        s.importLayout = [this](const QString &file, const QString &suggested) {
            importCalls.append({file, suggested});
            return importResult;
        };
        s.viewTemplates = [this]() {
            ++viewTemplatesCalls;
            return templates;
        };
        s.emptyLayoutTemplatePath = [this]() {
            ++emptyPathCalls;
            return emptyTemplatePath;
        };
        return s;
    }

    bool touchedNothing() const
    {
        return existsCalls.isEmpty() && importCalls.isEmpty() && viewTemplatesCalls == 0 && emptyPathCalls == 0;
    }
};

}

class CommandLineTest : public QObject
{
    Q_OBJECT

private:
    bool parse(QCommandLineParser &parser, const QStringList &args)
    {
        Latte::CommandLine::addOptions(parser);
        return parser.parse(QStringList{QStringLiteral("latte-dock")} + args);
    }

    //! Runs both halves of the choice, as main() does.
    Latte::CommandLine::StartupFailure choose(const QStringList &args, FakeStore &fake, Latte::CommandLine::StartupChoice &choice)
    {
        QCommandLineParser parser;
        const bool parsed = parse(parser, args);
        Q_ASSERT(parsed);
        Q_UNUSED(parsed)
        const auto store = fake.store();
        const auto first = Latte::CommandLine::chooseLayout(parser, store, choice);

        if (first != Latte::CommandLine::StartupFailure::None) {
            return first;
        }

        return Latte::CommandLine::resolveImports(parser, store, choice);
    }

private Q_SLOTS:
    void initTestCase();

    void everySwitchReadFromTheRawArgumentsParses_data();
    void everySwitchReadFromTheRawArgumentsParses();
    void developerSwitchesStayOutOfHelp();
    void valueOptionsTakeAValue();
    void shortFormsAreSet();
    void unknownSwitchIsRejected();

    void availableNamesFollowTheHeading();
    void emptyListPrintsOnlyTheNoneMessage();

    void noOptionsChooseNothing();
    void defaultLayoutBeatsLayout();
    void missingLayoutFails();
    void knownLayoutIsChosen();
    void importLayoutPassesFileAndNoSuggestedName();
    void importLayoutPassesSuggestedName();
    void importLayoutReplacesLayoutChoice();
    void failedImportLayoutIsReported();
    void memoryUsageSingle();
    void memoryUsageMultiple();
    void memoryUsageMultipleBeatsSingle();
    void memoryUsageUnsetStaysMinusOne();
    void addDockImportsEmptyTemplateWhenNoLayoutChosen();
    void addDockUsesSuggestedNameForTheImport();
    void addDockKeepsAChosenLayout();
    void addDockWithDefaultLayoutStillImportsEmptyTemplate();
    void addDockWithUnknownTemplateIsIgnored();
    void addDockWhoseImportFailsIsReported();
};

void CommandLineTest::initTestCase()
{
    KLocalizedString::setApplicationDomain("latte-dock");
}

void CommandLineTest::everySwitchReadFromTheRawArgumentsParses_data()
{
    QTest::addColumn<QString>("name");

    for (const char *name : {"events-sink", "graphics", "input", "layouter", "localgeometry", "mask",
                             "overloaded-icons", "spacers", "timers", "with-window", "kwinedges"}) {
        QTest::newRow(name) << QString::fromLatin1(name);
    }
}

void CommandLineTest::everySwitchReadFromTheRawArgumentsParses()
{
    QFETCH(QString, name);
    QCommandLineParser parser;
    QVERIFY(parse(parser, {QStringLiteral("--") + name}));
    QVERIFY(parser.isSet(name));
}

void CommandLineTest::developerSwitchesStayOutOfHelp()
{
    QCommandLineParser parser;
    Latte::CommandLine::addOptions(parser);
    const QString help = parser.helpText();

    QVERIFY(help.contains(QStringLiteral("--replace")));
    QVERIFY(help.contains(QStringLiteral("--add-dock")));

    // "--layout" is a visible option and a prefix of "--layouter", so only exact hidden names are checked.
    for (const char *hidden : {"--graphics", "--with-window", "--mask", "--timers", "--spacers", "--overloaded-icons",
                               "--kwinedges", "--localgeometry", "--layouter", "--debug-text", "--input",
                               "--events-sink", "--log-file"}) {
        QVERIFY2(!help.contains(QString::fromLatin1(hidden)), hidden);
    }
}

void CommandLineTest::valueOptionsTakeAValue()
{
    const QList<QPair<QString, QString>> cases{{QStringLiteral("debug-text"), QStringLiteral("foo")},
                                               {QStringLiteral("log-file"), QStringLiteral("/p")},
                                               {QStringLiteral("layout"), QStringLiteral("L")},
                                               {QStringLiteral("import-layout"), QStringLiteral("/f")},
                                               {QStringLiteral("suggested-layout-name"), QStringLiteral("S")},
                                               {QStringLiteral("import-full"), QStringLiteral("/f")},
                                               {QStringLiteral("add-dock"), QStringLiteral("T")}};

    for (const auto &c : cases) {
        QCommandLineParser parser;
        QVERIFY2(parse(parser, {QStringLiteral("--") + c.first, c.second}), qPrintable(c.first));
        QCOMPARE(parser.value(c.first), c.second);
    }
}

void CommandLineTest::shortFormsAreSet()
{
    for (const QString &arg : {QStringLiteral("-r"), QStringLiteral("-d"), QStringLiteral("--cc")}) {
        QCommandLineParser parser;
        QVERIFY2(parse(parser, {arg}), qPrintable(arg));
    }

    QCommandLineParser r;
    QVERIFY(parse(r, {QStringLiteral("-r")}));
    QVERIFY(r.isSet(QStringLiteral("replace")));

    QCommandLineParser d;
    QVERIFY(parse(d, {QStringLiteral("-d")}));
    QVERIFY(d.isSet(QStringLiteral("debug")));

    QCommandLineParser cc;
    QVERIFY(parse(cc, {QStringLiteral("--cc")}));
    QVERIFY(cc.isSet(QStringLiteral("clear-cache")));
}

void CommandLineTest::unknownSwitchIsRejected()
{
    QCommandLineParser parser;
    QVERIFY(!parse(parser, {QStringLiteral("--no-such")}));
}

void CommandLineTest::availableNamesFollowTheHeading()
{
    QTest::ignoreMessage(QtInfoMsg, "\"Heading\"");
    QTest::ignoreMessage(QtInfoMsg, "      \"One\"");
    QTest::ignoreMessage(QtInfoMsg, "      \"Two\"");
    Latte::CommandLine::printAvailable({QStringLiteral("One"), QStringLiteral("Two")}, QStringLiteral("Heading"), QStringLiteral("None"));
}

void CommandLineTest::emptyListPrintsOnlyTheNoneMessage()
{
    QTest::ignoreMessage(QtInfoMsg, "\"None\"");
    Latte::CommandLine::printAvailable({}, QStringLiteral("Heading"), QStringLiteral("None"));
}

void CommandLineTest::noOptionsChooseNothing()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({}, fake, choice), Latte::CommandLine::StartupFailure::None);
    QVERIFY(!choice.defaultLayout);
    QVERIFY(choice.layoutName.isEmpty());
    QVERIFY(choice.addViewTemplateName.isEmpty());
    QCOMPARE(choice.memoryUsage, -1);
    QVERIFY(fake.touchedNothing());
}

void CommandLineTest::defaultLayoutBeatsLayout()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--default-layout"), QStringLiteral("--layout"), QStringLiteral("X")}, fake, choice),
             Latte::CommandLine::StartupFailure::None);
    QVERIFY(choice.defaultLayout);
    QVERIFY(choice.layoutName.isEmpty());
    QVERIFY(fake.existsCalls.isEmpty());
}

void CommandLineTest::missingLayoutFails()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--layout"), QStringLiteral("Missing")}, fake, choice),
             Latte::CommandLine::StartupFailure::LayoutMissing);
    QCOMPARE(fake.existsCalls, QStringList{QStringLiteral("Missing")});
}

void CommandLineTest::knownLayoutIsChosen()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--layout"), QStringLiteral("Known")}, fake, choice), Latte::CommandLine::StartupFailure::None);
    QCOMPARE(choice.layoutName, QStringLiteral("Known"));
    QVERIFY(!choice.defaultLayout);
}

void CommandLineTest::importLayoutPassesFileAndNoSuggestedName()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--import-layout"), QStringLiteral("/f")}, fake, choice), Latte::CommandLine::StartupFailure::None);
    QCOMPARE(fake.importCalls.count(), 1);
    QCOMPARE(fake.importCalls.first().first, QStringLiteral("/f"));
    QVERIFY(fake.importCalls.first().second.isEmpty());
    QCOMPARE(choice.layoutName, QStringLiteral("Imported"));
}

void CommandLineTest::importLayoutPassesSuggestedName()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--import-layout"), QStringLiteral("/f"), QStringLiteral("--suggested-layout-name"), QStringLiteral("S")},
                    fake, choice),
             Latte::CommandLine::StartupFailure::None);
    QCOMPARE(fake.importCalls.count(), 1);
    QCOMPARE(fake.importCalls.first().second, QStringLiteral("S"));
}

void CommandLineTest::importLayoutReplacesLayoutChoice()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--layout"), QStringLiteral("Known"), QStringLiteral("--import-layout"), QStringLiteral("/f")},
                    fake, choice),
             Latte::CommandLine::StartupFailure::None);
    QCOMPARE(choice.layoutName, QStringLiteral("Imported"));
}

void CommandLineTest::failedImportLayoutIsReported()
{
    FakeStore fake;
    fake.importResult.clear();
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--import-layout"), QStringLiteral("/f")}, fake, choice),
             Latte::CommandLine::StartupFailure::ImportFailed);
}

void CommandLineTest::memoryUsageSingle()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--single")}, fake, choice), Latte::CommandLine::StartupFailure::None);
    QCOMPARE(choice.memoryUsage, (int)Latte::MemoryUsage::SingleLayout);
}

void CommandLineTest::memoryUsageMultiple()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--multiple")}, fake, choice), Latte::CommandLine::StartupFailure::None);
    QCOMPARE(choice.memoryUsage, (int)Latte::MemoryUsage::MultipleLayouts);
}

void CommandLineTest::memoryUsageMultipleBeatsSingle()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--single"), QStringLiteral("--multiple")}, fake, choice), Latte::CommandLine::StartupFailure::None);
    QCOMPARE(choice.memoryUsage, (int)Latte::MemoryUsage::MultipleLayouts);
}

void CommandLineTest::memoryUsageUnsetStaysMinusOne()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--layout"), QStringLiteral("Known")}, fake, choice), Latte::CommandLine::StartupFailure::None);
    QCOMPARE(choice.memoryUsage, -1);
}

void CommandLineTest::addDockImportsEmptyTemplateWhenNoLayoutChosen()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--add-dock"), QStringLiteral("T")}, fake, choice), Latte::CommandLine::StartupFailure::None);
    QCOMPARE(fake.importCalls.count(), 1);
    QCOMPARE(fake.importCalls.first().first, QStringLiteral("/empty/template"));
    QCOMPARE(fake.importCalls.first().second, QStringLiteral("T"));
    QCOMPARE(choice.layoutName, QStringLiteral("Imported"));
    QCOMPARE(choice.addViewTemplateName, QStringLiteral("T"));
}

void CommandLineTest::addDockUsesSuggestedNameForTheImport()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--add-dock"), QStringLiteral("T"), QStringLiteral("--suggested-layout-name"), QStringLiteral("S")},
                    fake, choice),
             Latte::CommandLine::StartupFailure::None);
    QCOMPARE(fake.importCalls.count(), 1);
    QCOMPARE(fake.importCalls.first().second, QStringLiteral("S"));
}

void CommandLineTest::addDockKeepsAChosenLayout()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--add-dock"), QStringLiteral("T"), QStringLiteral("--layout"), QStringLiteral("Known")}, fake, choice),
             Latte::CommandLine::StartupFailure::None);
    QVERIFY(fake.importCalls.isEmpty());
    QCOMPARE(choice.layoutName, QStringLiteral("Known"));
    QCOMPARE(choice.addViewTemplateName, QStringLiteral("T"));
}

void CommandLineTest::addDockWithDefaultLayoutStillImportsEmptyTemplate()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--add-dock"), QStringLiteral("T"), QStringLiteral("--default-layout")}, fake, choice),
             Latte::CommandLine::StartupFailure::None);
    QCOMPARE(fake.importCalls.count(), 1);
    QCOMPARE(fake.importCalls.first().first, QStringLiteral("/empty/template"));
    QCOMPARE(choice.layoutName, QStringLiteral("Imported"));
}

void CommandLineTest::addDockWithUnknownTemplateIsIgnored()
{
    FakeStore fake;
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--add-dock"), QStringLiteral("Unknown")}, fake, choice), Latte::CommandLine::StartupFailure::None);
    QVERIFY(choice.addViewTemplateName.isEmpty());
    QVERIFY(fake.importCalls.isEmpty());
}

void CommandLineTest::addDockWhoseImportFailsIsReported()
{
    FakeStore fake;
    fake.importResult.clear();
    Latte::CommandLine::StartupChoice choice;
    QCOMPARE(choose({QStringLiteral("--add-dock"), QStringLiteral("T")}, fake, choice), Latte::CommandLine::StartupFailure::ImportFailed);
}

QTEST_GUILESS_MAIN(CommandLineTest)
#include "commandlinetest.moc"
