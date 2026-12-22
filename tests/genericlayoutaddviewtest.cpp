/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// GenericLayout::addView gathers what a view needs from the containment's config, the screen
// pool and the add-view decision, then hands it to the view factory and reports a new view only
// when the factory made one. A recording factory stands in for the real one, so the request
// that reaches it and what addView does with the answer can be read in a headless Corona.
// The double builds views that are never initialised, shown or given a layout. The real factory
// needs a compositor and stays covered by the source guards.
//
// Two offscreen screens let the explicit-screen cases place a containment on a screen that is
// not the primary one.

#include "../app/layout/centrallayout.h"
#include "../app/layout/iviewfactory.h"
#include "../app/lattecorona.h"
#include "../app/plasmascreenid.h"
#include "../app/screenpool.h"
#include "../app/view/originalview.h"
#include "coronafixture.h"

#include <KConfig>
#include <KConfigGroup>

#include <QPointer>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <Plasma/Containment>

using namespace Latte;

namespace {

const QString LatteContainmentPlugin = QStringLiteral("org.kde.latte.containment");

class RecordingFactory : public Layout::IViewFactory
{
public:
    enum Answer { NoView,
                  MakesView,
                  MakesAndRegistersView };

    ~RecordingFactory() override { deleteViews(); }

    Latte::View *createView(Layout::GenericLayout *layout, const Layout::AddViewRequest &request) override
    {
        calls++;
        lastLayout = layout;
        lastRequest = request;

        if (answer == NoView) {
            return nullptr;
        }

        auto *view = new OriginalView(layout->corona(), request.nextScreen, request.byPassWM);
        made << view;

        if (answer == MakesAndRegistersView) {
            layout->registerLatteView(request.containment, view);
        }

        return view;
    }

    //! A view that is left alive with a containment would answer later cases' screen lookups
    void deleteViews()
    {
        qDeleteAll(made);
        made.clear();
    }

    int calls{0};
    Answer answer{NoView};
    Layout::GenericLayout *lastLayout{nullptr};
    Layout::AddViewRequest lastRequest;
    QList<QPointer<OriginalView>> made;
};

//! Deletes the views of a case on every exit path, including an early QVERIFY return
struct ViewsGuard
{
    explicit ViewsGuard(RecordingFactory &factory) : factory(factory) {}
    ~ViewsGuard() { factory.deleteViews(); }

    RecordingFactory &factory;
};

}

class GenericLayoutAddViewTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();

    void primaryViewIsRequestedOnThePrimaryScreen();
    void storedEdgeReachesTheFactory();
    void explicitViewIsRequestedOnItsOwnScreen();
    void explicitViewOnAScreenThatIsGoneIsNotCreated();
    void explicitViewThatWasNeverPlacedGoesToThePrimaryScreen();
    void byPassWMFollowsTheConfigForDodgingModes();
    void byPassWMIsDroppedForAlwaysVisibleModes();
    void viewsCountChangesOnlyWhenTheFactoryMadeAView();
    void containmentThatAlreadyHasAViewIsNotAddedAgain();
    void nothingIsRequestedWithoutACoronaOrALatteContainment();
    void cloneWithoutItsOriginalIsNotCreated();
    void cloneIsRequestedWithItsOriginalView();

private:
    Plasma::Containment *latteContainment() const;
    void placeOnScreen(Plasma::Containment *containment, int screenId) const;
    QScreen *secondaryScreen() const;

    XdgSandbox m_sandbox;
    Latte::Corona *m_corona{nullptr};
};

void GenericLayoutAddViewTest::initTestCase()
{
    QVERIFY(m_sandbox.arm());

    m_corona = buildHeadlessCorona();
    QVERIFY(m_corona->screenPool()->primaryScreen() != nullptr);
    QVERIFY2(secondaryScreen(), "needs the two screens of offscreen-two-screens.json");
}

QScreen *GenericLayoutAddViewTest::secondaryScreen() const
{
    QScreen *primary = m_corona->screenPool()->primaryScreen();

    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen != primary) {
            return screen;
        }
    }

    return nullptr;
}

Plasma::Containment *GenericLayoutAddViewTest::latteContainment() const
{
    Plasma::Containment *containment = m_corona->createContainment(LatteContainmentPlugin);

    if (containment && !containment->pluginMetaData().isValid()) {
        return nullptr;
    }

    return containment;
}

void GenericLayoutAddViewTest::placeOnScreen(Plasma::Containment *containment, int screenId) const
{
#if LATTE_LIBPLASMA_6_8_API
    setContainmentScreen(containment, screenId);
#else
    //! with no view and no layout the corona answers with the last screen the containment was given
    containment->config().writeEntry(QStringLiteral("lastScreen"), screenId);
    KConfigGroup group = containment->config();
    containment->restore(group);
#endif
}

void GenericLayoutAddViewTest::primaryViewIsRequestedOnThePrimaryScreen()
{
    RecordingFactory factory;
    ViewsGuard guard(factory);
    CentralLayout layout(nullptr, QString());
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);

    Plasma::Containment *containment = latteContainment();
    QVERIFY2(containment, "the Latte containment plugin did not resolve from the staged shell package");

    layout.addView(containment);

    QCOMPARE(factory.calls, 1);
    QCOMPARE(factory.lastLayout, &layout);

    const Layout::AddViewRequest &request = factory.lastRequest;
    QCOMPARE(request.containment, containment);
    QCOMPARE(request.nextScreen, m_corona->screenPool()->primaryScreen());
    QVERIFY(!request.isCloned);
    QVERIFY(request.clonedFrom == nullptr);
    QVERIFY(!request.byPassWM);
    QCOMPARE(request.viewdata.id, QString::number(containment->id()));
    QCOMPARE(request.viewdata.screen, m_corona->screenPool()->primaryScreenId());
}

void GenericLayoutAddViewTest::storedEdgeReachesTheFactory()
{
    RecordingFactory factory;
    ViewsGuard guard(factory);
    CentralLayout layout(nullptr, QString());
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);

    Plasma::Containment *containment = latteContainment();
    QVERIFY(containment);
    containment->config().writeEntry(QStringLiteral("location"), static_cast<int>(Plasma::Types::TopEdge));

    layout.addView(containment);

    QCOMPARE(factory.calls, 1);
    QCOMPARE(factory.lastRequest.viewdata.edge, Plasma::Types::TopEdge);
}

void GenericLayoutAddViewTest::explicitViewIsRequestedOnItsOwnScreen()
{
    RecordingFactory factory;
    ViewsGuard guard(factory);
    CentralLayout layout(nullptr, QString());
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);

    QScreen *other = secondaryScreen();
    const int otherId = m_corona->screenPool()->id(other->name());
    QVERIFY(otherId >= 0);
    QVERIFY(otherId != m_corona->screenPool()->primaryScreenId());

    Plasma::Containment *containment = latteContainment();
    QVERIFY(containment);
    containment->config().writeEntry(QStringLiteral("onPrimary"), false);
    placeOnScreen(containment, otherId);

    layout.addView(containment);

    QCOMPARE(factory.calls, 1);
    QCOMPARE(factory.lastRequest.nextScreen, other);
    QCOMPARE(factory.lastRequest.viewdata.screen, otherId);
}

void GenericLayoutAddViewTest::explicitViewOnAScreenThatIsGoneIsNotCreated()
{
    RecordingFactory factory;
    factory.answer = RecordingFactory::MakesView;
    ViewsGuard guard(factory);
    CentralLayout layout(nullptr, QString());
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);
    QSignalSpy viewsCount(&layout, &Layout::GenericLayout::viewsCountChanged);

    Plasma::Containment *containment = latteContainment();
    QVERIFY(containment);
    containment->config().writeEntry(QStringLiteral("onPrimary"), false);
    QVERIFY(!m_corona->screenPool()->hasScreenId(99));
    placeOnScreen(containment, 99);

    layout.addView(containment);

    QCOMPARE(factory.calls, 0);
    QCOMPARE(viewsCount.count(), 0);
}

void GenericLayoutAddViewTest::explicitViewThatWasNeverPlacedGoesToThePrimaryScreen()
{
    RecordingFactory factory;
    ViewsGuard guard(factory);
    CentralLayout layout(nullptr, QString());
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);

    Plasma::Containment *containment = latteContainment();
    QVERIFY(containment);
    containment->config().writeEntry(QStringLiteral("onPrimary"), false);
    QCOMPARE(latteScreenId(containment->screen()), NOSCREEN);

    layout.addView(containment);

    QCOMPARE(factory.calls, 1);
    QCOMPARE(factory.lastRequest.nextScreen, m_corona->screenPool()->primaryScreen());
}

void GenericLayoutAddViewTest::byPassWMFollowsTheConfigForDodgingModes()
{
    RecordingFactory factory;
    ViewsGuard guard(factory);
    CentralLayout layout(nullptr, QString());
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);

    Plasma::Containment *containment = latteContainment();
    QVERIFY(containment);
    //! the default mode, DodgeActive, is what addView reads while the key is absent
    QVERIFY(!containment->config().hasKey("visibility"));
    containment->config().writeEntry(QStringLiteral("byPassWM"), true);

    layout.addView(containment);

    QCOMPARE(factory.calls, 1);
    QVERIFY(factory.lastRequest.byPassWM);
}

void GenericLayoutAddViewTest::byPassWMIsDroppedForAlwaysVisibleModes()
{
    RecordingFactory factory;
    ViewsGuard guard(factory);
    CentralLayout layout(nullptr, QString());
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);

    Plasma::Containment *containment = latteContainment();
    QVERIFY(containment);
    containment->config().writeEntry(QStringLiteral("byPassWM"), true);
    containment->config().writeEntry(QStringLiteral("visibility"), static_cast<int>(Types::AlwaysVisible));

    layout.addView(containment);

    QCOMPARE(factory.calls, 1);
    QVERIFY(!factory.lastRequest.byPassWM);
}

void GenericLayoutAddViewTest::viewsCountChangesOnlyWhenTheFactoryMadeAView()
{
    RecordingFactory factory;
    ViewsGuard guard(factory);
    CentralLayout layout(nullptr, QString());
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);
    QSignalSpy viewsCount(&layout, &Layout::GenericLayout::viewsCountChanged);

    Plasma::Containment *first = latteContainment();
    QVERIFY(first);

    factory.answer = RecordingFactory::NoView;
    layout.addView(first);
    QCOMPARE(factory.calls, 1);
    QCOMPARE(viewsCount.count(), 0);

    Plasma::Containment *second = latteContainment();
    QVERIFY(second);

    factory.answer = RecordingFactory::MakesView;
    layout.addView(second);
    QCOMPARE(factory.calls, 2);
    QCOMPARE(viewsCount.count(), 1);
}

void GenericLayoutAddViewTest::containmentThatAlreadyHasAViewIsNotAddedAgain()
{
    RecordingFactory factory;
    factory.answer = RecordingFactory::MakesAndRegistersView;
    ViewsGuard guard(factory);
    CentralLayout layout(nullptr, QString());
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);
    QSignalSpy viewsCount(&layout, &Layout::GenericLayout::viewsCountChanged);

    Plasma::Containment *containment = latteContainment();
    QVERIFY(containment);

    layout.addView(containment);
    QCOMPARE(factory.calls, 1);
    QVERIFY(layout.hasLatteView(containment));
    QCOMPARE(viewsCount.count(), 1);

    layout.addView(containment);
    QCOMPARE(factory.calls, 1);
    QCOMPARE(viewsCount.count(), 1);
}

void GenericLayoutAddViewTest::nothingIsRequestedWithoutACoronaOrALatteContainment()
{
    RecordingFactory factory;
    ViewsGuard guard(factory);

    {
        CentralLayout layout(nullptr, QString());
        layout.setCorona(m_corona);
        layout.setViewFactory(&factory);

        layout.addView(nullptr);
        QCOMPARE(factory.calls, 0);

        //! a containment whose plugin is not the Latte one
        Plasma::Containment *notLatte = m_corona->createContainment(QStringLiteral("null"));
        QVERIFY(notLatte);
        layout.addView(notLatte);
        QCOMPARE(factory.calls, 0);
    }

    {
        CentralLayout noCorona(nullptr, QString());
        noCorona.setViewFactory(&factory);

        Plasma::Containment *containment = latteContainment();
        QVERIFY(containment);
        noCorona.addView(containment);
        QCOMPARE(factory.calls, 0);
    }
}

void GenericLayoutAddViewTest::cloneWithoutItsOriginalIsNotCreated()
{
    RecordingFactory factory;
    ViewsGuard guard(factory);
    CentralLayout layout(nullptr, QString());
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);

    //! an inactive layout asks its file whether it holds the original. With an empty path
    //! KConfig opens the application's own rc, which has no such containment.
    QVERIFY(!layout.isActive());

    Plasma::Containment *clone = latteContainment();
    QVERIFY(clone);
    clone->config().writeEntry(QStringLiteral("isClonedFrom"), 424242);

    layout.addView(clone);

    QCOMPARE(factory.calls, 0);
}

void GenericLayoutAddViewTest::cloneIsRequestedWithItsOriginalView()
{
    RecordingFactory factory;
    ViewsGuard guard(factory);

    Plasma::Containment *sourceContainment = latteContainment();
    QVERIFY(sourceContainment);

    //! the layout file has to list the original, because an inactive layout asks the file
    QTemporaryDir files;
    QVERIFY(files.isValid());
    const QString path = files.filePath(QStringLiteral("addview-clone-source.layout.latte"));
    {
        KSharedConfigPtr ptr = KSharedConfig::openConfig(path);
        KConfigGroup conts(ptr, QStringLiteral("Containments"));
        conts.group(QString::number(sourceContainment->id())).writeEntry(QStringLiteral("plugin"), LatteContainmentPlugin);
        ptr->sync();
    }

    CentralLayout layout(nullptr, path, QStringLiteral("addview-clone-source"));
    layout.setCorona(m_corona);
    layout.setViewFactory(&factory);
    QVERIFY(!layout.isActive());

    QPointer<OriginalView> source = new OriginalView(m_corona, m_corona->screenPool()->primaryScreen(), false);
    source->setContainment(sourceContainment);
    layout.registerLatteView(sourceContainment, source);
    factory.made << source;

    Plasma::Containment *clone = latteContainment();
    QVERIFY(clone);
    clone->config().writeEntry(QStringLiteral("isClonedFrom"), static_cast<int>(sourceContainment->id()));

    layout.addView(clone);

    QCOMPARE(factory.calls, 1);
    QVERIFY(factory.lastRequest.isCloned);
    QCOMPARE(factory.lastRequest.clonedFrom, source.data());
    QCOMPARE(factory.lastRequest.containment, clone);
}

QTEST_MAIN(GenericLayoutAddViewTest)

#include "genericlayoutaddviewtest.moc"
