/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Pins the Plasma 6 ContainmentItem::createApplet contract that
// AlternativesHelper::onAlternativesTriggered relies on. Latte swaps an applet
// for an alternative via QMetaObject::invokeMethod(containmentItem,
// "createApplet", ...). Plasma 6 changed the geometry argument from QPoint to a
// QRectF hint; passing the wrong type makes the invoke fail to resolve and the
// swap silently no-op. This reads the method off the metaobject of the type
// libplasma registers for QML and fails if its signature stops being
// createApplet(QString, QVariantList, QRectF) returning a Plasma::Applet
// pointer, flagging that the helper's Q_ARGs need to follow.
//
// Reading the registered type works on every libplasma. The plasmoid module's
// .qmltypes file does not: libplasma only installs the module, and so that
// file, from 6.5 on.

#include "plasmoidregistration.h"

#include <QMetaMethod>
#include <QMetaObject>
#include <QMetaType>
#include <QObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QtTest>

class AlternativesCreateAppletTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void createAppletTakesQRectFGeometry();
};

void AlternativesCreateAppletTest::createAppletTakesQRectFGeometry()
{
    // Get libplasma to register ContainmentItem for QML, the way it does for a shell. Where
    // the registration comes from depends on the libplasma version and on where it is
    // installed: from 6.5 it is an on-disk QML module that may sit in any prefix on the QML
    // import path, not only Qt's own; before that libplasma registers the types from C++ the
    // first time a shell asks for an applet item. So import the module first, and only when the
    // engine says it is not installed fall back to triggering the C++ registration. Any other
    // import failure is a real problem and must not be hidden by the fallback.
    QQmlEngine engine;
    QQmlComponent importer(&engine);
    importer.setData("import QtQml\nimport org.kde.plasma.plasmoid\nQtObject {}", QUrl());
    QString importErrors;
    if (importer.status() != QQmlComponent::Ready) {
        // Only this module being absent calls for the fallback. A missing module that the
        // plasmoid module itself imports is reported with the same wording and is a broken
        // install, so match the module by name.
        importErrors = importer.errorString();
        QVERIFY2(importErrors.contains(QLatin1String("module \"org.kde.plasma.plasmoid\" is not installed")), qPrintable(importErrors));
        PlasmaRegistration::triggerPlasmoidModule();
    }

    // The type is registered under its C++ name; QML instances are pointers to it.
    const QMetaType type = QMetaType::fromName("ContainmentItem*");
    QVERIFY2(type.isValid(), qPrintable(QStringLiteral("libplasma did not register ContainmentItem for QML. %1").arg(importErrors)));
    const QMetaObject *mo = type.metaObject();
    QVERIFY(mo);

    const int idx = mo->indexOfMethod("createApplet(QString,QVariantList,QRectF)");
    QVERIFY2(idx >= 0, "ContainmentItem has no createApplet(QString,QVariantList,QRectF)");

    // The helper invokes it with Q_RETURN_ARG(Plasma::Applet *, ...).
    const QMetaMethod method = mo->method(idx);
    QCOMPARE(method.returnMetaType().name(), "Plasma::Applet*");
    QCOMPARE(method.parameterNames().value(2), QByteArrayLiteral("geom"));
}

QTEST_MAIN(AlternativesCreateAppletTest)

#include "alternativescreateapplettest.moc"
