/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Layout template names are identities (file names, startup lookups), so they must
// stay English whatever the desktop language is. Only the label shown in the New
// Layout menu is translated. This runs in its own process because the language list
// of KLocalizedString is process-global and templatesmanagertest assumes English.

#include "coronafixture.h"
#include "../app/templates/templatesmanager.h"
#include "../app/data/layoutdata.h"
#include "../app/data/layoutstable.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>
#include <QtTest>

using namespace Latte;

class TemplateNameLocaleTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();

    // keep first: a missing catalog must fail here, not leave the rest vacuous
    void germanCatalogIsLoaded();
    void displayNameTranslatesTheShippedDefaultAndEmpty();
    void displayNameLeavesOtherTemplatesAlone();
    void storedNamesStayUntranslated();

private:
    XdgSandbox m_sandbox;
    Latte::Corona *m_corona{nullptr};
    Templates::Manager *m_tm{nullptr};
};

void TemplateNameLocaleTest::initTestCase()
{
    KLocalizedString::setApplicationDomain("latte-dock");
    KLocalizedString::setLanguages({QStringLiteral("de")});

    QVERIFY(m_sandbox.arm());
    QVERIFY(QDir(m_sandbox.configHome()).mkpath(QStringLiteral("latte/templates")));

    m_corona = buildHeadlessCorona();
    m_tm = new Templates::Manager(m_corona);
    m_tm->init();
}

void TemplateNameLocaleTest::cleanupTestCase()
{
    delete m_tm;
    m_tm = nullptr;
    // Leak the Corona: its headless teardown can re-enter live-shell paths.
    m_corona = nullptr;
    KLocalizedString::clearLanguages();
}

void TemplateNameLocaleTest::germanCatalogIsLoaded()
{
    QCOMPARE(i18nc("default layout template name", "Default"), QStringLiteral("Standard"));
    QCOMPARE(i18nc("empty layout template name", "Empty"), QStringLiteral("Leer"));
    QCOMPARE(i18n("Default"), QStringLiteral("Default"));
}

void TemplateNameLocaleTest::displayNameTranslatesTheShippedDefaultAndEmpty()
{
    Data::Layout def = m_tm->layoutTemplateForName(QStringLiteral("Default"));
    Data::Layout empty = m_tm->layoutTemplateForName(QStringLiteral("Empty"));

    QCOMPARE(Templates::layoutTemplateDisplayName(def), QStringLiteral("Standard"));
    QCOMPARE(Templates::layoutTemplateDisplayName(empty), QStringLiteral("Leer"));
}

void TemplateNameLocaleTest::displayNameLeavesOtherTemplatesAlone()
{
    QCOMPARE(Templates::layoutTemplateDisplayName(m_tm->layoutTemplateForName(QStringLiteral("Extended"))),
             QStringLiteral("Extended"));

    Data::Layout userTemplate;
    userTemplate.isTemplate = true;
    userTemplate.name = QStringLiteral("Default");
    userTemplate.id = QDir::homePath() + QStringLiteral("/x/Default.layout.latte");
    QVERIFY(!userTemplate.isSystemTemplate());
    QCOMPARE(Templates::layoutTemplateDisplayName(userTemplate), QStringLiteral("Default"));

    Data::Layout notTemplate;
    notTemplate.isTemplate = false;
    notTemplate.name = QStringLiteral("Default");
    QCOMPARE(Templates::layoutTemplateDisplayName(notTemplate), QStringLiteral("Default"));
}

void TemplateNameLocaleTest::storedNamesStayUntranslated()
{
    Data::LayoutsTable templates = m_tm->layoutTemplates();
    QCOMPARE(templates[0u].name, QStringLiteral("Default"));
    QCOMPARE(templates[1u].name, QStringLiteral("Empty"));
    QVERIFY(m_tm->hasLayoutTemplate(QStringLiteral("Default")));
    QVERIFY(!m_tm->hasLayoutTemplate(QStringLiteral("Standard")));

    const QString path = m_tm->newLayout(QString(), QStringLiteral("Default"));
    QVERIFY(path.endsWith(QStringLiteral("Default.layout.latte")));
    QVERIFY(QFile::exists(path));
}

QTEST_MAIN(TemplateNameLocaleTest)

#include "templatenamelocaletest.moc"
