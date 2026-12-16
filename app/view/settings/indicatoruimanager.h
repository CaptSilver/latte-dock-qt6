/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef INDICATORUIMANAGER_H
#define INDICATORUIMANAGER_H

//Qt
#include <functional>

#include <QList>
#include <QObject>
#include <QQuickItem>
#include <QPointer>

// moc needs the full type to register a metatype for the pointer used below.
Q_MOC_INCLUDE("view/view.h")

namespace Latte {
class QmlObjectLoader;
class View;
}

namespace Latte {
namespace Indicator {
class Factory;
}
}

namespace Latte {
namespace ViewPart {
class PrimaryConfigView;
}
}

namespace Latte {
namespace ViewPart {
namespace Config {

struct IndicatorUiData
{
    QString type;
    QString pluginPath;
    QPointer<Latte::QmlObjectLoader> ui;
    bool stale{false};
};

class IndicatorUiManager : public QObject
{
    Q_OBJECT

public:
    IndicatorUiManager(ViewPart::PrimaryConfigView *parent);
    IndicatorUiManager(Latte::Indicator::Factory *factory, QObject *parent = nullptr);
    ~IndicatorUiManager() override;

    //! ui() without the Latte::View: the settings window cannot be built without a real
    //! containment, so this is what a test drives. 'indicator' is what the page sees as its
    //! 'indicator' context property, 'typeOrder' is a type's position among the indicator tabs.
    void showUi(const QString &type, QObject *indicator, const std::function<int(const QString &)> &typeOrder);

public Q_SLOTS:
    Q_INVOKABLE void addIndicator();
    Q_INVOKABLE void downloadIndicator();
    Q_INVOKABLE void removeIndicator(QString pluginId);
    Q_INVOKABLE void setParentItem(QQuickItem *parentItem);
    Q_INVOKABLE void ui(const QString &type, Latte::View *view);

    Q_INVOKABLE int index(const QString &type);
private:
    bool contains(const QString &type);

    void onIndicatorChanged(const QString &type);
    void onIndicatorRemoved(const QString &type);
    void dropUi(const QString &type);

    void hideAllUi();
    void showNextIndicator();

private:
    QQuickItem *m_parentItem{nullptr};
    QPointer<Latte::Indicator::Factory> m_factory;

    QList<IndicatorUiData> m_uidata;

};

}
}
}

#endif

