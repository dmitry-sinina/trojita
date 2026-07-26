/* Copyright (C) 2006 - 2014 Jan Kundrát <jkt@flaska.net>

   This file is part of the Trojita Qt IMAP e-mail client,
   http://trojita.flaska.net/

   This program is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation; either version 2 of
   the License or (at your option) version 3 or any later version
   accepted by the membership of KDE e.V. (or its successor approved
   by the membership of KDE e.V.), which shall act as a proxy
   defined in Section 14 of version 3 of the license.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "Common/SettingsNames.h"
#include "EmbeddedWebView.h"
#include "MessageView.h"
#include "Gui/Util.h"

#include <QAbstractScrollArea>
#include <QAction>
#include <QApplication>
#include <QDesktopServices>
#include <QLayout>
#include <QMouseEvent>
#include <QScrollBar>
#include <QStyle>
#include <QStyleFactory>
#include <QTimer>

#include <QtMath>
#include <QWebEngineCookieStore>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include "Common/Application.h"
#include "Imap/Model/Utils.h"
#include "Imap/Network/MsgPartNetAccessManager.h"
#include "Imap/Network/MsgPartSchemeHandler.h"

#include <QDebug>

namespace Gui
{

EmbeddedWebView::EmbeddedWebView(QWidget *parent, QNetworkAccessManager *networkManager, QSettings *profileSettings)
    : QWebEngineView(parent)
    , m_scrollParent(nullptr)
    , m_autoScrollPixels(0)
    , m_staticWidth(0)
    , m_settings(profileSettings)
    , m_profile(nullptr)
    , m_schemeHandler(nullptr)
    , m_interceptor(nullptr)
    , m_heightLocked(false)
    // addCustomStylesheet() (called below, before loadColorScheme()) reads
    // m_colorScheme, so it must have a defined value from the outset.
    , m_colorScheme(ColorScheme::System)
{
    // set to expanding, ie. "freely" - this is important so the widget will attempt to shrink below the sizehint!
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setFocusPolicy(Qt::StrongFocus); // not by the wheel

    // Share one off-the-record profile per MessageView, owned by (and thus keyed
    // to) its network access manager. The NAM outlives the individual message
    // pages (MessageView deletes the part widgets before the NAM), so the profile
    // always outlives its pages -- which is exactly what QtWebEngine requires and
    // avoids the "Release of profile requested but WebEnginePage still not
    // deleted" warning that a per-view profile produced on every message switch.
    // It also stops a multipart message from spinning up several Chromium profiles.
    auto *nam = qobject_cast<Imap::Network::MsgPartNetAccessManager *>(networkManager);
    const QString profileName = QStringLiteral("trojita-msgview-profile");
    if (nam) {
        m_profile = nam->findChild<QWebEngineProfile *>(profileName, Qt::FindDirectChildrenOnly);
    }
    if (!m_profile) {
        // Off-the-record: no on-disk cache, cookies or storage, and fully separate
        // from any other application's (e.g. the system browser's) data.
        m_profile = new QWebEngineProfile(nam ? static_cast<QObject *>(nam) : this);
        m_profile->setObjectName(profileName);
        m_profile->setPersistentCookiesPolicy(QWebEngineProfile::NoPersistentCookies);
        m_profile->setHttpCacheType(QWebEngineProfile::NoCache);
        // Preserve the Trojita-specific User-Agent the WebKit backend used (via
        // UserAgentWebPage) instead of leaking Chromium's default UA when the user
        // enables remote content.
        m_profile->setHttpUserAgent(QStringLiteral("Trojita/%1; %2")
                                        .arg(Common::Application::version, Imap::Mailbox::systemPlatformVersion()));
        // Email needs no cookies at all; block every cookie so nothing is ever
        // stored or sent, not even in memory for the current session.
        m_profile->cookieStore()->setCookieFilter([](const QWebEngineCookieStore::FilterRequest &) {
            return false;
        });
        if (nam) {
            // Serve inline body parts (cid:, trojita-imap:) from the message model.
            m_schemeHandler = new Imap::Network::MsgPartSchemeHandler(nam, m_profile);
            m_profile->installUrlSchemeHandler(QByteArrayLiteral("cid"), m_schemeHandler);
            m_profile->installUrlSchemeHandler(QByteArrayLiteral("trojita-imap"), m_schemeHandler);
            // Default-deny external (http/https) content, driving the suppression banner.
            m_interceptor = new Imap::Network::ExternalContentInterceptor(nam, m_profile);
            m_profile->setUrlRequestInterceptor(m_interceptor);
        }
    } else {
        // Reusing the shared profile: grab its scheme handler so this view can
        // still push its colour-scheme <style> into served HTML.
        m_schemeHandler = m_profile->findChild<Imap::Network::MsgPartSchemeHandler *>(QString(), Qt::FindDirectChildrenOnly);
    }

    // Ownership/destruction order matters: the page must be destroyed before the
    // profile it uses, or QtWebEngine warns ("Release of profile requested but
    // WebEnginePage still not deleted") and mis-orders Chromium teardown. The
    // profile is owned by the network access manager (shared per MessageView),
    // which outlives every message page. We create the page parentless so
    // setPage() transfers its ownership to this view; the page is thus destroyed
    // with the view, while the profile lives on with the NAM -- so the profile
    // always outlives its pages. (In the fallback with no NAM the profile is a
    // child of the view; the page, view-owned, is still torn down first.)
    auto *pg = new ErrorCheckingPage(m_profile, nullptr);
    setPage(pg);

    QWebEngineSettings *s = pg->settings();
    s->setAttribute(QWebEngineSettings::JavascriptEnabled, false);
    s->setAttribute(QWebEngineSettings::LocalStorageEnabled, false);
    s->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    s->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, false);
    s->setAttribute(QWebEngineSettings::ErrorPageEnabled, false);
    s->setAttribute(QWebEngineSettings::ScreenCaptureEnabled, false);
    s->setAttribute(QWebEngineSettings::PluginsEnabled, false);
    // Hide the page's own scrollbars. Scrolling is handled by the enclosing
    // scroll area; without this, sub-pixel rounding (content ~0.5px wider/taller
    // than the viewport) makes WebEngine show spurious scrollbars, most visibly a
    // permanent horizontal one. Wheel/keyboard scrolling still works for the rare
    // over-long message that scrolls internally.
    s->setAttribute(QWebEngineSettings::ShowScrollBars, false);

    // Setup shortcut for the standard copy action
    QAction *copyAction = pg->action(QWebEnginePage::Copy);
    copyAction->setShortcut(tr("Ctrl+C"));
    addAction(copyAction);

    // The contents size is reported asynchronously; it drives our height.
    connect(pg, &QWebEnginePage::contentsSizeChanged, this, &EmbeddedWebView::handleContentsSizeChanged);
    connect(this, &QWebEngineView::loadFinished, this, &EmbeddedWebView::handlePageLoadFinished);
    connect(this, &QWebEngineView::loadStarted, this, [this]() {
        // Start each load unlocked and with a small viewport so the first
        // contentsSize we see is the true content height, not a viewport-coupled
        // value.
        m_heightLocked = false;
        setFixedHeight(1);
    });

    m_autoScrollTimer = new QTimer(this);
    m_autoScrollTimer->setInterval(50);
    connect(m_autoScrollTimer, &QTimer::timeout, this, &EmbeddedWebView::autoScroll);

    m_sizeContrainTimer = new QTimer(this);
    m_sizeContrainTimer->setInterval(50);
    m_sizeContrainTimer->setSingleShot(true);
    connect(m_sizeContrainTimer, &QTimer::timeout, this, &EmbeddedWebView::constrainSize);

    setContextMenuPolicy(Qt::NoContextMenu);
    findScrollParent();

    addCustomStylesheet(QString());

    loadColorScheme();
}

void EmbeddedWebView::constrainSize()
{
    // The width is driven by the layout (Expanding policy fills the cell) -- or
    // pinned via setStaticWidth() for large plain-text parts -- so there is no
    // width to compute here. This runs on a genuine window/scroll-area
    // resize: drop the height lock and reset to a 1px viewport so the next
    // contentsSizeChanged reports the true content height for the new width and
    // re-locks. (Scrollbar-induced width jitter does not resize the scroll area,
    // so it does not reach here and cannot start an oscillation.)
    m_sizeContrainTimer->stop();
    m_heightLocked = false;
    setFixedHeight(1);
}

void EmbeddedWebView::handleContentsSizeChanged(const QSizeF &size)
{
    // We must size the widget to the content height (the enclosing scroll area
    // does the scrolling for normal messages), but QWebEngineView is its own
    // viewport, so the reported content height can depend on the current widget
    // height -- for some messages even inversely -- and naive chasing loops
    // forever. Strategy: take the height ONCE, from the first measurement after a
    // load (loadStarted forces a 1px viewport, at which the reported size is the
    // true content height), then LOCK it and ignore every further signal. A real
    // reflow (the window being resized) unlocks us via constrainSize(); we must
    // NOT unlock on the small width jitter caused by the outer scrollbar toggling,
    // or that becomes a fresh oscillation.
    if (m_heightLocked)
        return;

    const int wanted = qCeil(size.height());
    if (wanted <= 0)
        return; // nothing rendered yet (0px viewport); wait for a real measurement

    // Unlike WebKit's QWebView (a CPU-raster widget that can be made arbitrarily
    // tall inside an outer scroll area), QWebEngineView is GPU-composited and its
    // backing texture is bounded by the max texture size (~16384px * devicePixel
    // ratio). Messages that fit are sized exactly to their content; taller ones
    // are bounded to the visible viewport and scroll their own content.
    const qreal dpr = devicePixelRatioF() > 0 ? devicePixelRatioF() : 1.0;
    const int gpuSafe = qMax(1, int(15000.0 / dpr));
    int h = wanted;
    if (wanted > gpuSafe) {
        const int vp = (m_scrollParent && m_scrollParent->height() > 0)
                ? m_scrollParent->height() : gpuSafe;
        h = qMin(vp, gpuSafe);
    }

    setFixedHeight(qMax(h, 1));
    m_heightLocked = true;
}

void EmbeddedWebView::handlePageLoadFinished()
{
    loadColorScheme();
    constrainSize();
    // QWebEnginePage::contentsSizeChanged only fires when the content is taller
    // than the current viewport, so short messages that fit never emit it and
    // would stay at their initial (near-zero) height. Poll the size explicitly
    // once the load has settled; handleContentsSizeChanged() takes this one
    // measurement and then locks (m_heightLocked), so this cannot loop. A deferred
    // call gives the render process a moment to publish the final layout size.
    QTimer::singleShot(0, this, [this]() {
        if (page())
            handleContentsSizeChanged(page()->contentsSize());
    });
}

void EmbeddedWebView::showEvent(QShowEvent *se)
{
    QWebEngineView::showEvent(se);
    if (isWindow()) {
        resize(640, 480);
    } else if (!m_scrollParent) {
        // Needed so handleContentsSizeChanged knows the viewport height for the
        // rare over-long message; the width itself is layout-driven.
        findScrollParent();
    }
}

void EmbeddedWebView::addCustomStylesheet(const QString &css)
{
    m_customCss = css;

    // Resolve the effective background/foreground for the active colour scheme.
    // QtWebEngine has no user-stylesheet API, so these end up applied by
    // prepending a <style> to served HTML (via the scheme handler) and by the
    // plain-text markup path reading m_bgColor/m_fgColor.
    QColor bg = palette().color(QPalette::Active, QPalette::Base);
    QColor fg = palette().color(QPalette::Active, QPalette::Text);
    bool forced = false;

    switch (m_colorScheme) {
    case ColorScheme::BlackOnWhite:
        bg = Qt::white;
        fg = Qt::black;
        forced = true; // use !important so the message cannot override it
        break;
    case ColorScheme::AdjustedSystem: {
        // Nudge a light foreground down towards mid-grey on a dark background so
        // that mail specifying only one of the two colours stays legible.
        const int v = bg.value();
        if (v < 96 && fg.value() > 128 + v / 2) {
            int h, s, vv, a;
            fg.getHsv(&h, &s, &vv, &a);
            fg.setHsv(h, s, 128 + v / 2, a);
        }
        break;
    }
    case ColorScheme::System:
        break;
    }

    m_bgColor = bg;
    m_fgColor = fg;

    // Link colours: on a dark background the browser's default blue links are hard
    // to read, so derive them from the palette for the theme-following schemes.
    // For the forced black-on-white scheme use standard link colours on white.
    QColor link, linkVisited;
    if (m_colorScheme == ColorScheme::BlackOnWhite) {
        link = QColor(0x00, 0x00, 0xee);
        linkVisited = QColor(0x55, 0x1a, 0x8b);
    } else {
        link = palette().color(QPalette::Active, QPalette::Link);
        linkVisited = palette().color(QPalette::Active, QPalette::LinkVisited);
    }

    if (m_schemeHandler) {
        const QString imp = forced ? QStringLiteral(" !important") : QString();
        QString rules = QStringLiteral("body { background-color: %1%3; color: %2%3; }\n")
                            .arg(bg.name(), fg.name(), imp);
        rules += QStringLiteral("a:link { color: %1%3; }\na:visited { color: %2%3; }\n")
                     .arg(link.name(), linkVisited.name(), imp);
        rules += m_customCss;
        m_schemeHandler->setBodyStyle(rules);
    }

    if (page())
        page()->setBackgroundColor(bg);
}

ErrorCheckingPage::ErrorCheckingPage(QWebEngineProfile *profile, QObject *parent):
    QWebEnginePage(profile, parent)
{
}

bool ErrorCheckingPage::acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame)
{
    Q_UNUSED(isMainFrame);
    const QString scheme = url.scheme().toLower();

    if (type == QWebEnginePage::NavigationTypeLinkClicked) {
        // A user-initiated link click: open external links in the desktop browser,
        // never navigate this embedded view.
        if (scheme == QLatin1String("http") || scheme == QLatin1String("https")) {
            QDesktopServices::openUrl(url);
        } else if (scheme == QLatin1String("mailto")) {
            // The mailto: scheme is registered by Gui::MainWindow and handled internally;
            // even if it wasn't, opening a third-party application in response to a
            // user-initiated click does not pose a security risk
            QUrl betterUrl(url);
            betterUrl.setScheme(scheme);
            QDesktopServices::openUrl(betterUrl);
        }
        return false; // never navigate within the embedded view
    }

    // Any other navigation is not a user click (the initial document load, a
    // <meta http-equiv="refresh">, a server/script redirect, a form submit...).
    // Only allow our own document schemes -- the message itself and its inline
    // parts. Everything else, in particular http(s), is refused so a message
    // cannot navigate the view to an external page on its own (which would
    // otherwise slip through when the user has enabled remote content).
    return scheme.isEmpty() || scheme == QLatin1String("trojita-imap")
            || scheme == QLatin1String("cid") || scheme == QLatin1String("data")
            || scheme == QLatin1String("about");
}


// ---- backend-independent implementation ----

void EmbeddedWebView::changeEvent(QEvent *e)
{
    QWebEngineView::changeEvent(e);
    if (e->type() == QEvent::ParentChange)
        findScrollParent();
}

bool EmbeddedWebView::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_scrollParent) {
        if (e->type() == QEvent::Resize) {
            if (!m_staticWidth)
                m_sizeContrainTimer->start();
        } else if (e->type() == QEvent::Enter) {
            m_autoScrollPixels = 0;
            m_autoScrollTimer->stop();
        }
    }
    return QWebEngineView::eventFilter(o, e);
}

void EmbeddedWebView::autoScroll()
{
    if (!(m_scrollParent && m_autoScrollPixels)) {
        m_autoScrollPixels = 0;
        m_autoScrollTimer->stop();
        return;
    }
    if (QScrollBar *bar = static_cast<QAbstractScrollArea*>(m_scrollParent)->verticalScrollBar()) {
        bar->setValue(bar->value() + m_autoScrollPixels);
    }
}

void EmbeddedWebView::mouseMoveEvent(QMouseEvent *e)
{
    if ((e->buttons() & Qt::LeftButton) && m_scrollParent) {
        m_autoScrollPixels = 0;
        const QPoint pos = mapTo(m_scrollParent, e->pos());
        if (pos.y() < 0)
            m_autoScrollPixels = pos.y();
        else if (pos.y() > m_scrollParent->rect().height())
            m_autoScrollPixels = pos.y() - m_scrollParent->rect().height();
        autoScroll();
        m_autoScrollTimer->start();
    }
    QWebEngineView::mouseMoveEvent(e);
}

void EmbeddedWebView::mouseReleaseEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton)) {
        m_autoScrollPixels = 0;
        m_autoScrollTimer->stop();
    }
    QWebEngineView::mouseReleaseEvent(e);
}

void EmbeddedWebView::findScrollParent()
{
    if (m_scrollParent)
        m_scrollParent->removeEventFilter(this);
    m_scrollParent = nullptr;
    // Walk up to the QAbstractScrollArea that scrolls our MessageView. The width
    // is layout-driven (see constrainSize), so we only need the scroll area here
    // to bound over-long messages (handleContentsSizeChanged) and to react to its
    // resize events.
    QWidget *runner = this;
    while (runner) {
        QWidget *p = runner->parentWidget();
        if (p && qobject_cast<MessageView*>(runner) && // is this a MessageView?
            p->objectName() == QLatin1String("qt_scrollarea_viewport") && // in a viewport?
            qobject_cast<QAbstractScrollArea*>(p->parentWidget())) { // that is used?
            m_scrollParent = p->parentWidget();
            break; // then we have our actual message view
        }
        runner = p;
    }
    if (m_scrollParent)
        m_scrollParent->installEventFilter(this);
}

QSize EmbeddedWebView::sizeHint() const
{
    return QSize(32,32); // the web view returns 800x600 what will lead to too wide pages for our implementation
}

QWidget *EmbeddedWebView::scrollParent() const
{
    return m_scrollParent;
}

void EmbeddedWebView::setStaticWidth(int staticWidth)
{
    m_staticWidth = staticWidth;
    // Large plain-text parts are rendered in a fixed monospace column (see
    // SimplePartWidget): pin the view to that width instead of letting it stretch
    // to the layout, so huge text is laid out to a stable width rather than
    // reflowed to the window on every resize, and the enclosing scroll area
    // scrolls horizontally instead. The
    // normal (dynamic) case keeps the Expanding, layout-driven width that avoids
    // the horizontal-scrollbar oscillation. Static-width views are also exempted
    // from the resize-driven constrainSize() in eventFilter(), so pinning the
    // width here cannot start an oscillation.
    if (m_staticWidth > 0) {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        setFixedWidth(m_staticWidth);
    } else {
        setMaximumWidth(QWIDGETSIZE_MAX);
        setMinimumWidth(0);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
}

int EmbeddedWebView::staticWidth() const
{
    return m_staticWidth;
}

std::map<EmbeddedWebView::ColorScheme, QString> EmbeddedWebView::supportedColorSchemes()
{
    std::map<EmbeddedWebView::ColorScheme, QString> map;
    map[ColorScheme::System] = tr("System colors");
    map[ColorScheme::AdjustedSystem] = tr("System theme adjusted for better contrast");
    map[ColorScheme::BlackOnWhite] = tr("Black on white, forced");
    return map;
}

void EmbeddedWebView::setColorScheme(const ColorScheme colorScheme)
{
    m_colorScheme = colorScheme;
    addCustomStylesheet(m_customCss);
}

/**
 * @brief EmbeddedWebView::loadColorScheme loads and applies a color scheme setting from the profile config.
 */
void EmbeddedWebView::loadColorScheme()
{
    ColorScheme schemeId = m_settings
            ? m_settings->value(Common::SettingsNames::msgViewColorScheme, QVariant::fromValue(ColorScheme::System)).value<ColorScheme>()
            : ColorScheme::System;
    setColorScheme(schemeId);
}

/**
 * @brief EmbeddedWebView::changeColorScheme saves and applies passed configuration of a color scheme setting.
 */
void EmbeddedWebView::changeColorScheme(const ColorScheme colorScheme)
{
    if (m_settings)
        m_settings->setValue(Common::SettingsNames::msgViewColorScheme, QVariant::fromValue(colorScheme).toInt());
    setColorScheme(colorScheme);
    // Re-render so the new scheme takes effect live. Only reload views backed by a
    // real URL (HTML parts served via the scheme handler, which now injects the
    // updated <style>). The plain-text path renders via setHtml() and thus has an
    // empty URL -- reloading it would blank the view -- so it picks up the new
    // colours the next time the message is opened.
    if (!url().isEmpty())
        reload();
}

}
