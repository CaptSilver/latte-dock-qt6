/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "subconfigview.h"

//local
#include <config-latte.h>
#include "../positionergeometry.h"
#include "../panelshadows_p.h"
#include "../view.h"
#include "../../lattecorona.h"
#include "../../layouts/manager.h"
#include "../../plasma/extended/theme.h"
#include "../../settings/universalsettings.h"
#include "../../shortcuts/globalshortcuts.h"
#include "../../shortcuts/shortcutstracker.h"
#include "../../wm/abstractwindowinterface.h"
#include "../../wm/waylandlayershell.h"

// KDE
#include <KWindowEffects>
#include <KWindowSystem>

// Plasma
#include <Plasma/Plasma>

namespace Latte {
namespace ViewPart {

SubConfigView::SubConfigView(Latte::View *view, const QString &title, const bool &isNormalWindow)
    : QQuickView(nullptr),
      m_isNormalWindow(isNormalWindow)
{
    m_corona = qobject_cast<Latte::Corona *>(view->containment()->corona());

    //! NOTE: setupWaylandIntegration() is intentionally NOT called here. It needs a
    //! valid m_latteView (for screen/location), but m_latteView is assigned later by
    //! the subclass through setParentView()->initParentView(). Under the old
    //! PlasmaShellSurface path the surface was created reactively on the
    //! SurfaceCreated platform event (after the view was set); LayerShellQt instead
    //! requires the layer config to be applied before the window is first shown, so
    //! we configure it from initParentView() once m_latteView is known and before show().

    if (KWindowSystem::isPlatformX11()) {
        m_corona->wm()->registerIgnoredWindow(winId());
    } else {
        connect(this, &QWindow::windowTitleChanged, this, &SubConfigView::updateWaylandId);
        connect(m_corona->wm(), &WindowSystem::AbstractWindowInterface::latteWindowAdded, this, &SubConfigView::updateWaylandId);
    }

    m_validTitle = title;
    setTitle(m_validTitle);

    setScreen(view->screen());
    setIcon(qGuiApp->windowIcon());

    if (!m_isNormalWindow) {
        setFlags(wFlags());
        m_corona->wm()->setViewExtraFlags(this, true);
    }

    m_screenSyncTimer.setSingleShot(true);
    m_screenSyncTimer.setInterval(100);

    connections << connect(&m_screenSyncTimer, &QTimer::timeout, this, [this]() {
        if (!m_latteView) {
            return;
        }

        setScreen(m_latteView->screen());

        if (KWindowSystem::isPlatformX11()) {
            if (m_isNormalWindow) {
                setFlags(wFlags());
                m_corona->wm()->setViewExtraFlags(this, false, Latte::Types::NormalWindow);
            }
        }

        syncGeometry();
    });

    m_showTimer.setSingleShot(true);
    m_showTimer.setInterval(0);

    connections << connect(&m_showTimer, &QTimer::timeout, this, [this]() {
        syncSlideEffect();
        show();
    });
}

SubConfigView::~SubConfigView()
{
    qDebug() << validTitle() << " deleting...";

    m_corona->dialogShadows()->removeWindow(this);

    m_corona->wm()->unregisterIgnoredWindow(KWindowSystem::isPlatformX11() ? winId() : m_waylandWindowId);

    for (const auto &var : connections) {
        QObject::disconnect(var);
    }

    for (const auto &var : viewconnections) {
        QObject::disconnect(var);
    }
}

void SubConfigView::init()
{
    qDebug() << validTitle() << " : initialization started...";

    setDefaultAlphaBuffer(true);
    setColor(Qt::transparent);

    rootContext()->setContextProperty(QStringLiteral("viewConfig"), this);
    rootContext()->setContextProperty(QStringLiteral("shortcutsEngine"), m_corona->globalShortcuts()->shortcutsTracker());

    if (m_corona) {
        rootContext()->setContextProperty(QStringLiteral("universalSettings"), m_corona->universalSettings());
        rootContext()->setContextProperty(QStringLiteral("layoutsManager"), m_corona->layoutsManager());
        rootContext()->setContextProperty(QStringLiteral("themeExtended"), m_corona->themeExtended());
    }


}

Qt::WindowFlags SubConfigView::wFlags() const
{
    return (flags() | Qt::FramelessWindowHint) & ~Qt::WindowDoesNotAcceptFocus;
}

QString SubConfigView::validTitle() const
{
    return m_validTitle;
}

Latte::WindowSystem::WindowId SubConfigView::trackedWindowId()
{
    if (KWindowSystem::isPlatformWayland() && m_waylandWindowId.toString().isEmpty()) {
        updateWaylandId();
    }

    return !KWindowSystem::isPlatformWayland() ? winId() :  m_waylandWindowId;
}

Latte::Corona *SubConfigView::corona() const
{
    return m_corona;
}

Latte::View *SubConfigView::parentView() const
{
    return m_latteView;
}

void SubConfigView::setParentView(Latte::View *view, const bool &immediate)
{
    if (m_latteView == view) {
        return;
    }

    initParentView(view);
}

void SubConfigView::initParentView(Latte::View *view)
{
    for (const auto &var : viewconnections) {
        QObject::disconnect(var);
    }

    m_latteView = view;

    viewconnections << connect(m_latteView->positioner(), &ViewPart::Positioner::canvasGeometryChanged, this, &SubConfigView::syncGeometry);

    rootContext()->setContextProperty(QStringLiteral("plasmoid"), m_latteView->containment());
    rootContext()->setContextProperty(QStringLiteral("latteView"), m_latteView);

    //! Apply the wlr-layer-shell configuration now that m_latteView is valid. The
    //! layer config must be set before the window is first shown, so we skip it if
    //! the window is already visible (re-parenting a live config window).
    if (!isVisible()) {
        setupWaylandIntegration();
    }
}

void SubConfigView::requestActivate()
{
    if (KWindowSystem::isPlatformWayland()) {
        updateWaylandId();
        m_corona->wm()->requestActivate(m_waylandWindowId);
    } else {
        QQuickView::requestActivate();
    }
}

void SubConfigView::showAfter(int msecs)
{
    if (isVisible()) {
        return;
    }

    m_showTimer.setInterval(msecs);
    m_showTimer.start();

}

// syncSlideEffect() casts a SlideEdge to a Slide, which is only right while the enumerators match
static_assert(static_cast<int>(PositionerGeometry::SlideEdge::None) == static_cast<int>(WindowSystem::AbstractWindowInterface::Slide::None),
              "SlideEdge and AbstractWindowInterface::Slide must stay in step");
static_assert(static_cast<int>(PositionerGeometry::SlideEdge::Top) == static_cast<int>(WindowSystem::AbstractWindowInterface::Slide::Top),
              "SlideEdge and AbstractWindowInterface::Slide must stay in step");
static_assert(static_cast<int>(PositionerGeometry::SlideEdge::Left) == static_cast<int>(WindowSystem::AbstractWindowInterface::Slide::Left),
              "SlideEdge and AbstractWindowInterface::Slide must stay in step");
static_assert(static_cast<int>(PositionerGeometry::SlideEdge::Bottom) == static_cast<int>(WindowSystem::AbstractWindowInterface::Slide::Bottom),
              "SlideEdge and AbstractWindowInterface::Slide must stay in step");
static_assert(static_cast<int>(PositionerGeometry::SlideEdge::Right) == static_cast<int>(WindowSystem::AbstractWindowInterface::Slide::Right),
              "SlideEdge and AbstractWindowInterface::Slide must stay in step");

void SubConfigView::syncSlideEffect()
{
    if (!m_latteView || !m_latteView->containment()) {
        return;
    }

    const auto edge = PositionerGeometry::slideEdge(m_latteView->containment()->location());

    if (edge == PositionerGeometry::SlideEdge::None) {
        qDebug() << staticMetaObject.className() << "wrong location";
    }

    m_corona->wm()->slideWindow(*this, static_cast<WindowSystem::AbstractWindowInterface::Slide>(edge));
}

void SubConfigView::hideConfigWindow()
{
    if (KWindowSystem::isPlatformWayland()) {
        //!NOTE: Avoid crash in wayland environment with qt5.9
        close();
    } else {
        hide();
    }
}

void SubConfigView::setEnabledBorders(KSvg::FrameSvg::EnabledBorders borders)
{
    if (m_enabledBorders != borders) {
        m_enabledBorders = borders;

        m_corona->dialogShadows()->addWindow(this, m_enabledBorders);

        Q_EMIT enabledBordersChanged();
    }
}

void SubConfigView::applyDialogBackgroundEffects()
{
    //! Don't apply any effect before the wayland surface is created under wayland
    //! https://bugs.kde.org/show_bug.cgi?id=392890
    if (KWindowSystem::isPlatformWayland() && !isVisible()) {
        return;
    }

    if (!m_background) {
        m_background = new KSvg::FrameSvg(this);
    }

    if (m_background->imagePath() != QStringLiteral("dialogs/background")) {
        m_background->setImagePath(QStringLiteral("dialogs/background"));
    }

    m_background->setEnabledBorders(m_enabledBorders);
    m_background->resizeFrame(size());

    QRegion mask = m_background->mask();

    QRegion fixedMask = mask.isNull() ? QRegion(QRect(0,0,width(),height())) : mask;

    if (!fixedMask.isEmpty()) {
        setMask(fixedMask);
    } else {
        setMask(QRegion());
    }

    KWindowEffects::enableBlurBehind(this, true, fixedMask);
}

void SubConfigView::trackSizeForDialogBackgroundEffects()
{
    connect(this, &QQuickView::widthChanged, this, &SubConfigView::applyDialogBackgroundEffects);
    connect(this, &QQuickView::heightChanged, this, &SubConfigView::applyDialogBackgroundEffects);
    connect(this, &QQuickView::statusChanged, this, [this](QQuickView::Status status) {
        if (status == QQuickView::Ready) {
            applyDialogBackgroundEffects();
        }
    });
}

void SubConfigView::setupWaylandIntegration()
{
    if (!KWindowSystem::isPlatformWayland() || !m_latteView || !m_latteView->containment()) {
        return;
    }

    namespace LS = Latte::WindowSystem::LayerShell;
    LS::configureView(this, m_latteView->screen(),
                      static_cast<Plasma::Types::Location>(m_latteView->location()), Latte::Types::Center);
    LS::setFocusPolicy(this, /*takesFocus=*/true);

    updateWaylandId();
    syncGeometry();
}

void SubConfigView::showEvent(QShowEvent *ev)
{
    QQuickView::showEvent(ev);

    if (KWindowSystem::isPlatformWayland()) {
        //! readd shadows after hiding because the window shadows are not shown again after first showing
        m_corona->dialogShadows()->addWindow(this, m_enabledBorders);
    }
}

void SubConfigView::updateWaylandId()
{
    Latte::WindowSystem::WindowId newId = m_corona->wm()->winIdFor(QStringLiteral("latte-dock"), validTitle());

    if (m_waylandWindowId != newId) {
        if (!m_waylandWindowId.isNull()) {
            m_corona->wm()->unregisterIgnoredWindow(m_waylandWindowId);
        }

        m_waylandWindowId = newId;
        m_corona->wm()->registerIgnoredWindow(m_waylandWindowId);
    }
}

KSvg::FrameSvg::EnabledBorders SubConfigView::enabledBorders() const
{
    return m_enabledBorders;
}

}
}
