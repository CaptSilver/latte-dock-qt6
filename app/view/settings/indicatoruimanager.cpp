/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "indicatoruimanager.h"

// local
#include "primaryconfigview.h"
#include "../view.h"
#include "../indicator/indicator.h"
#include "../../lattecorona.h"
#include "../../indicator/factory.h"
#include "../../qmlobjectloader.h"
#include "../../tools/qmlinvoke.h"

// Qt
#include <QFileDialog>
#include <QFileInfo>
#include <QQmlEngine>
#include <QTimer>

// KDE
#include <KLocalizedString>
#include <KPluginMetaData>

namespace Latte {
namespace ViewPart {
namespace Config {

IndicatorUiManager::IndicatorUiManager(ViewPart::PrimaryConfigView *parent)
    : IndicatorUiManager(parent->corona() ? parent->corona()->indicatorFactory() : nullptr, parent)
{
}

IndicatorUiManager::IndicatorUiManager(Latte::Indicator::Factory *factory, QObject *parent)
    : QObject(parent),
      m_factory(factory)
{
    qmlRegisterAnonymousType<Latte::ViewPart::Config::IndicatorUiManager>("latte-dock", 1);

    if (m_factory) {
        connect(m_factory, &Latte::Indicator::Factory::indicatorChanged, this, &IndicatorUiManager::onIndicatorChanged);
        connect(m_factory, &Latte::Indicator::Factory::indicatorRemoved, this, &IndicatorUiManager::onIndicatorRemoved);
    }
}

IndicatorUiManager::~IndicatorUiManager()
{
    m_uidata.clear();
}

bool IndicatorUiManager::contains(const QString &type)
{
    return (index(type) >= 0);
}

int IndicatorUiManager::index(const QString &type)
{
    for (int i=0; i<m_uidata.count(); ++i) {
        if (m_uidata[i].type == type) {
            return i;
        }
    }

    return -1;
}

void IndicatorUiManager::onIndicatorChanged(const QString &type)
{
    //! the page may be the one on screen, and only the next request runs the QML that
    //! swaps pages, so it is replaced then instead of deleted here
    const int i = index(type);

    if (i > -1) {
        m_uidata[i].stale = true;
    }
}

void IndicatorUiManager::onIndicatorRemoved(const QString &type)
{
    //! the factory reports a removal a second late and also after an update, when the
    //! id is registered again and its page is about to be rebuilt
    if (m_factory && !m_factory->pluginExists(type)) {
        dropUi(type);
    }
}

void IndicatorUiManager::dropUi(const QString &type)
{
    const int i = index(type);

    if (i < 0) {
        return;
    }

    QPointer<Latte::QmlObjectLoader> loader = m_uidata.takeAt(i).ui;

    if (loader) {
        //! the engine answers a load by url from its component cache, so a page rebuilt from an
        //! edited file would still come from the old one. trimComponentCache() only drops
        //! property metadata and left the stale page in place; clearing drops the cached
        //! components, except those a live object still uses, so other docks keep theirs.
        //! The page goes first because a component in use survives the clear. The loader can
        //! hold the last reference on the engine, hence the guard.
        QPointer<QQmlEngine> engine = loader->engine();
        delete loader;

        if (engine) {
            engine->clearComponentCache();
        }
    }
}

void IndicatorUiManager::setParentItem(QQuickItem *parentItem)
{
    m_parentItem = parentItem;
}

void IndicatorUiManager::hideAllUi()
{
    for (int i=0; i<m_uidata.count(); ++i) {
        if (m_uidata[i].ui) {
            //! config ui has already been created and can be provided again
            QQuickItem *qmlItem = qobject_cast<QQuickItem*>(m_uidata[i].ui->rootObject());
            if (qmlItem) {
                qmlItem->setVisible(false);
            }
        }
    }
}

void IndicatorUiManager::showNextIndicator()
{
    if (!m_parentItem) {
        return;
    }

    //! the page is the config window's own QML, so a miss is a broken build rather than an
    //! applet that simply does not offer the method - worth saying out loud.
    if (!invokeIfPresent(m_parentItem, "showNextIndicator()")) {
        qDebug() << "indicator parent page function showNextIndicator() was not found...";
    }
}

void IndicatorUiManager::ui(const QString &type, Latte::View *view)
{
    showUi(type, view->indicator(), [view](const QString &t) {
        return view->indicator()->index(t);
    });
}

void IndicatorUiManager::showUi(const QString &type, QObject *indicator, const std::function<int(const QString &)> &typeOrder)
{
    if (!m_parentItem || !m_factory) {
        return;
    }

    int typeIndex = index(type);

    if (typeIndex > -1 && m_uidata[typeIndex].stale) {
        dropUi(type);
        typeIndex = -1;
    }

    if (typeIndex > -1 && m_uidata[typeIndex].ui) {
        m_uidata[typeIndex].ui->rootContext()->setContextProperty(QStringLiteral("indicator"), indicator);

        //! config ui has already been created and can be provided again
        QQuickItem *qmlItem = qobject_cast<QQuickItem*>(m_uidata[typeIndex].ui->rootObject());
        if (qmlItem) {
            qmlItem->setParentItem(m_parentItem);
            showNextIndicator();
        }
        return;
    }

    //! type needs to be created again
    KPluginMetaData metadata = m_factory->metadata(type);

    if (metadata.isValid()) {
        QString uiPath = metadata.value(QStringLiteral("X-Latte-ConfigUi"));

        if (!uiPath.isEmpty()) {
            IndicatorUiData uidata;

            uidata.ui = new QmlObjectLoader(this);
            uidata.pluginPath = QFileInfo(metadata.fileName()).absolutePath();
            uidata.type = type;

            uidata.ui->setTranslationDomain(QStringLiteral("latte_indicator_") + metadata.pluginId());
            uidata.ui->rootContext()->setContextProperty(QStringLiteral("dialog"), m_parentItem);
            uidata.ui->rootContext()->setContextProperty(QStringLiteral("indicator"), indicator);
            uiPath = uidata.pluginPath + QStringLiteral("/package/") + uiPath;

            if (!uidata.ui->load(QUrl::fromLocalFile(uiPath))) {
                delete uidata.ui;
                return;
            }

            int newTypeIndex = typeOrder(type);
            int newPos = -1;

            for (int i=0; i<m_uidata.count(); ++i) {
                int oldTypeIndex = typeOrder(m_uidata[i].type);

                if (oldTypeIndex > newTypeIndex) {
                    newPos = i;
                    break;
                }
            }

            if (newPos == -1) {
                m_uidata << uidata;
            } else {
                m_uidata.insert(newPos, uidata);
            }

            QQuickItem *qmlItem = qobject_cast<QQuickItem*>(uidata.ui->rootObject());
            if (qmlItem) {
                qmlItem->setParentItem(m_parentItem);
                showNextIndicator();
            }
        }
    }
}

void IndicatorUiManager::addIndicator()
{
    QFileDialog *fileDialog = new QFileDialog(nullptr
                                              , i18nc("add indicator", "Add Indicator")
                                              , QDir::homePath()
                                              , QStringLiteral("indicator.latte"));

    fileDialog->setFileMode(QFileDialog::AnyFile);
    fileDialog->setAcceptMode(QFileDialog::AcceptOpen);
    fileDialog->setDefaultSuffix(QStringLiteral("indicator.latte"));

    QStringList filters;
    filters << QString(i18nc("add indicator file", "Latte Indicator") + QStringLiteral("(*.indicator.latte)"));
    fileDialog->setNameFilters(filters);

    connect(fileDialog, &QFileDialog::finished, fileDialog, &QFileDialog::deleteLater);

    connect(fileDialog, &QFileDialog::fileSelected, this, [&](const QString & file) {
        qDebug() << "Trying to import indicator file ::: " << file;
        Latte::Indicator::Factory::importIndicatorFile(file);
    });

    fileDialog->open();
}

void IndicatorUiManager::downloadIndicator()
{
    //! call asynchronously in order to not crash when view settings window
    //! loses focus and it closes
    QTimer::singleShot(0, [factory = m_factory]() {
        if (factory) {
            factory->downloadIndicator();
        }
    });
}

void IndicatorUiManager::removeIndicator(QString pluginId)
{    //! call asynchronously in order to not crash when view settings window
    //! loses focus and it closes
    QTimer::singleShot(0, [factory = m_factory, pluginId]() {
        if (factory) {
            factory->removeIndicator(pluginId);
        }
    });
}


}
}
}
