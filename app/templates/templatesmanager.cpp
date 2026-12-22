/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "templatesmanager.h"

// local
#include "../coronahelpers.h"
#include "../layout/abstractlayout.h"
#include "../layout/centrallayout.h"
#include "../layouts/importer.h"
#include "../layouts/manager.h"
#include "../layouts/storage.h"
#include "../view/view.h"
#include "../lattecorona.h"

// Qt
#include <QDir>
#include <QRegularExpression>

// KDE
#include <KDirWatch>
#include <KLocalizedString>

namespace Latte {
namespace Templates {

QString layoutTemplateDisplayName(const Data::Layout &layoutTemplate)
{
    if (!layoutTemplate.isSystemTemplate()) {
        return layoutTemplate.name;
    }

    if (layoutTemplate.name == QLatin1String(DEFAULTLAYOUTTEMPLATENAME)) {
        return i18nc("default layout template name", "Default");
    }

    if (layoutTemplate.name == QLatin1String(EMPTYLAYOUTTEMPLATENAME)) {
        return i18nc("empty layout template name", "Empty");
    }

    return layoutTemplate.name;
}

Manager::Manager(Latte::Corona *corona, QObject *parent)
    : QObject(parent),
      m_corona(corona)
{
    KDirWatch::self()->addDir(Layouts::Importer::layoutTemplatesUserDir(), KDirWatch::WatchFiles);
    connect(KDirWatch::self(), &KDirWatch::created, this, &Manager::onCustomTemplatesCountChanged);
    connect(KDirWatch::self(), &KDirWatch::deleted, this, &Manager::onCustomTemplatesCountChanged);
    connect(KDirWatch::self(), &KDirWatch::dirty, this, &Manager::onCustomTemplatesCountChanged);
}

Manager::~Manager()
{
}

void Manager::init()
{
    connect(this, &Manager::viewTemplatesChanged, m_corona->layoutsManager(), &Latte::Layouts::Manager::viewTemplatesChanged);

    initLayoutTemplates();
    initViewTemplates();
}

void Manager::initLayoutTemplates()
{
    m_layoutTemplates.clear();
    initLayoutTemplates(m_corona->kPackage().filePath("templates"));
    initLayoutTemplates(Layouts::Importer::layoutTemplatesUserDir());
    Q_EMIT layoutTemplatesChanged();
}

void Manager::initViewTemplates()
{
    m_viewTemplates.clear();
    initViewTemplates(m_corona->kPackage().filePath("templates"));
    initViewTemplates(Layouts::Importer::layoutTemplatesUserDir());
    Q_EMIT viewTemplatesChanged();
}

void Manager::initLayoutTemplates(const QString &path)
{
    QDir templatesDir(path);
    QStringList filter;
    filter.append(QStringLiteral("*") + CoronaHelpers::LAYOUTEXTENSION);
    QStringList templates = templatesDir.entryList(filter, QDir::Files | QDir::Hidden | QDir::NoSymLinks);

    for (int i=0; i<templates.count(); ++i) {
        QString templatePath = templatesDir.path() + QStringLiteral("/") + templates[i];
        if (!m_layoutTemplates.containsId(templatePath)) {
            CentralLayout layouttemplate(this, templatePath);

            Data::Layout tdata = layouttemplate.data();
            tdata.isTemplate = true;

            m_layoutTemplates << tdata;
        }
    }
}

void Manager::initViewTemplates(const QString &path)
{
    bool istranslated = (m_corona->kPackage().filePath("templates") == path);

    QDir templatesDir(path);
    QStringList filter;
    filter.append(QStringLiteral("*") + CoronaHelpers::VIEWEXTENSION);
    QStringList templates = templatesDir.entryList(filter, QDir::Files | QDir::Hidden | QDir::NoSymLinks);

    for (int i=0; i<templates.count(); ++i) {
        QString templatePath = templatesDir.path() + QStringLiteral("/") + templates[i];

        if (!m_viewTemplates.containsId(templatePath)) {
            Data::Generic vdata;
            vdata.id = templatePath;
            QString tname = CoronaHelpers::strippedLatteName(templatePath, {CoronaHelpers::VIEWEXTENSION});

            if (istranslated) {
                QByteArray tnamechars = tname.toUtf8();
                vdata.name = i18nc("view template name", tnamechars.constData());
            } else {
                vdata.name = tname;
            }

            m_viewTemplates << vdata;
        }
    }
}

Data::Layout Manager::layoutTemplateForName(const QString &layoutName)
{
    if (m_layoutTemplates.containsName(layoutName)) {
        QString layoutid = m_layoutTemplates.idForName(layoutName);
        return m_layoutTemplates[layoutid];
    }

    return Data::Layout();
}

Data::LayoutsTable Manager::layoutTemplates()
{
    Data::LayoutsTable templates;

    QString id = m_layoutTemplates.idForName(QLatin1String(DEFAULTLAYOUTTEMPLATENAME));
    templates << m_layoutTemplates[id];
    id = m_layoutTemplates.idForName(QLatin1String(EMPTYLAYOUTTEMPLATENAME));
    templates << m_layoutTemplates[id];

    for (int i=0; i<m_layoutTemplates.rowCount(); ++i) {
        if ( m_layoutTemplates[i].name != QLatin1String(DEFAULTLAYOUTTEMPLATENAME)
             && m_layoutTemplates[i].name != QLatin1String(EMPTYLAYOUTTEMPLATENAME)
             && m_layoutTemplates[i].name != QLatin1String(Layout::MULTIPLELAYOUTSHIDDENNAME)) {
            templates << m_layoutTemplates[i];
        }
    }

    return templates;
}

Data::GenericBasicTable Manager::viewTemplates()
{
    return m_viewTemplates;
}

QString Manager::newLayout(QString layoutName, QString layoutTemplate)
{
    if (!m_layoutTemplates.containsName(layoutTemplate)) {
        return QString();
    }

    if (layoutName.isEmpty()) {
        layoutName = Layouts::Importer::uniqueLayoutName(layoutTemplate);
    } else {
        layoutName = Layouts::Importer::uniqueLayoutName(layoutName);
    }

    QString newLayoutPath = Layouts::Importer::layoutUserFilePath(layoutName);

    Data::Layout dlayout = layoutTemplateForName(layoutTemplate);

    if (!QFile::copy(dlayout.id, newLayoutPath)) {
        qWarning() << "layout could not be created from the template:" << dlayout.id << "->" << newLayoutPath;
        return QString();
    }

    qDebug() << "adding layout : " << layoutName << " based on layout template:" << layoutTemplate;

    Q_EMIT newLayoutAdded(newLayoutPath);

    return newLayoutPath;
}

bool Manager::exportTemplate(const QString &originFile, const QString &destinationFile, const Data::AppletsTable &approvedApplets)
{
    return Latte::Layouts::Storage::self()->exportTemplate(originFile, destinationFile, approvedApplets);
}

bool Manager::exportTemplate(const Latte::View *view, const QString &destinationFile, const Data::AppletsTable &approvedApplets)
{
    return Latte::Layouts::Storage::self()->exportTemplate(view->layout(), view->containment(), destinationFile, approvedApplets);
}

void Manager::onCustomTemplatesCountChanged(const QString &file)
{
    if (file.startsWith(Layouts::Importer::layoutTemplatesUserDir())) {
        if (file.endsWith(CoronaHelpers::LAYOUTEXTENSION)) {
            initLayoutTemplates();
        } else if (file.endsWith(CoronaHelpers::VIEWEXTENSION)) {
            initViewTemplates();
        }
    }
}

void Manager::importSystemLayouts()
{
    for (int i=0; i<m_layoutTemplates.rowCount(); ++i) {
        if (m_layoutTemplates[i].isSystemTemplate()) {
            QString userLayoutPath = Layouts::Importer::layoutUserFilePath(m_layoutTemplates[i].name);

            if (!QFile(userLayoutPath).exists()) {
                QFile(m_layoutTemplates[i].id).copy(userLayoutPath);
                qDebug() << "adding layout : " << userLayoutPath << " based on layout template:" << m_layoutTemplates[i].name;
            }
        }
    }
}

QString Manager::proposedTemplateAbsolutePath(QString templateFilename)
{
    QString tempfilename = templateFilename;

    if (tempfilename.endsWith(CoronaHelpers::LAYOUTEXTENSION)) {
        QString clearedname = CoronaHelpers::strippedLatteName(tempfilename, {CoronaHelpers::LAYOUTEXTENSION});
        tempfilename = uniqueLayoutTemplateName(clearedname) + CoronaHelpers::LAYOUTEXTENSION;
    } else if (tempfilename.endsWith(CoronaHelpers::VIEWEXTENSION)) {
        QString clearedname = CoronaHelpers::strippedLatteName(tempfilename, {CoronaHelpers::VIEWEXTENSION});
        tempfilename = uniqueViewTemplateName(clearedname) + CoronaHelpers::VIEWEXTENSION;
    }

    return Layouts::Importer::layoutTemplatesUserDir() + QStringLiteral("/") + tempfilename;
}

bool Manager::hasCustomLayoutTemplate(const QString &templateName) const
{
    for (int i=0; i<m_layoutTemplates.rowCount(); ++i) {
        if (m_layoutTemplates[i].name == templateName && !m_layoutTemplates[i].isSystemTemplate()) {
            return true;
        }
    }

    return false;
}

bool Manager::hasLayoutTemplate(const QString &templateName) const
{
    return m_layoutTemplates.containsName(templateName);
}

bool Manager::hasViewTemplate(const QString &templateName) const
{
    return m_viewTemplates.containsName(templateName);
}

QString Manager::viewTemplateFilePath(const QString templateName) const
{
    if (m_viewTemplates.containsName(templateName)) {
        return m_viewTemplates.idForName(templateName);
    }

    return QString();
}

QString Manager::viewTemplateFileFor(const QString &nameOrFile) const
{
    const QString file = viewTemplateFilePath(nameOrFile);
    return file.isEmpty() ? nameOrFile : file;
}

void Manager::installCustomLayoutTemplate(const QString &templateFilePath)
{
    if (!templateFilePath.endsWith(CoronaHelpers::LAYOUTEXTENSION)) {
        return;
    }

    QString layoutName = CoronaHelpers::strippedLatteName(templateFilePath, {CoronaHelpers::LAYOUTEXTENSION});

    QString destinationFilePath = Layouts::Importer::layoutTemplatesUserDir() + QStringLiteral("/") + layoutName + CoronaHelpers::LAYOUTEXTENSION;

    if (hasCustomLayoutTemplate(layoutName)) {
        QFile(destinationFilePath).remove();
    }

    QFile(templateFilePath).copy(destinationFilePath);
}

QString Manager::uniqueLayoutTemplateName(QString name) const
{
    int pos_ = name.lastIndexOf(QRegularExpression(QStringLiteral(" - [0-9]+")));

    if (hasLayoutTemplate(name) && pos_ > 0) {
        name = name.left(pos_);
    }

    int i = 2;

    QString namePart = name;

    while (hasLayoutTemplate(name)) {
        name = namePart + QStringLiteral(" - ") + QString::number(i);
        i++;
    }

    return name;
}

QString Manager::uniqueViewTemplateName(QString name) const
{
    int pos_ = name.lastIndexOf(QRegularExpression(QStringLiteral(" - [0-9]+")));

    if (hasViewTemplate(name) && pos_ > 0) {
        name = name.left(pos_);
    }

    int i = 2;

    QString namePart = name;

    while (hasViewTemplate(name)) {
        name = namePart + QStringLiteral(" - ") + QString::number(i);
        i++;
    }

    return name;
}

QString Manager::templateName(const QString &filePath)
{
    return CoronaHelpers::strippedLatteName(filePath, {CoronaHelpers::LAYOUTEXTENSION, CoronaHelpers::VIEWEXTENSION});
}

//! Nothing calls this. It keeps message extraction aware of the view template names,
//! which initViewTemplates() translates from a runtime string.
void Manager::exposeTranslatedTemplateNames()
{
    //! dock/panel templates default names
    i18nc("view template name", "Default Dock");
    i18nc("view template name", "Default Panel");
    i18nc("view template name", "Empty Panel");
}

}
}
