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
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFontDatabase>
#include <QMenu>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTextDocument>
#include <QWheelEvent>

#include "configure.cmake.h"
#include <QWebEngineContextMenuRequest>
#include <QWebEnginePage>
#include <QWebEngineSettings>

#include "SimplePartWidget.h"
#include "Common/MetaTypes.h"
#include "Common/Paths.h"
#include "Composer/Mailto.h"
#include "Gui/MessageView.h" // so that the compiler knows that it's a QObject
#include "Gui/Util.h"
#include "Imap/Encoders.h"
#include "Imap/Model/ItemRoles.h"
#include "Imap/Model/MailboxTree.h"
#include "Imap/Model/Model.h"
#include "Imap/Network/FileDownloadManager.h"
#include "Imap/Model/Utils.h"
#include "UiUtils/Color.h"
#include "UiUtils/IconLoader.h"

namespace Gui
{

SimplePartWidget::SimplePartWidget(QWidget *parent, Imap::Network::MsgPartNetAccessManager *manager,
                                   const QModelIndex &partIndex, MessageView *messageView):
    EmbeddedWebView(parent, manager, messageView->profileSettings()), m_partIndex(partIndex), m_messageView(messageView), m_netAccessManager(manager)
{
    Q_ASSERT(partIndex.isValid());

    if (m_messageView) {
        connect(this, &EmbeddedWebView::loadStarted, m_messageView, &MessageView::onWebViewLoadStarted);
        connect(this, &EmbeddedWebView::loadFinished, m_messageView, &MessageView::onWebViewLoadFinished);
    }

    // QtWebEngine cannot return the rendered plain text synchronously, so keep a
    // cached copy up to date for quoteMe() (used when replying). toPlainText()'s
    // callback runs asynchronously and may fire after this widget is destroyed
    // (e.g. the message was switched), so guard it with a QPointer to avoid a
    // use-after-free when writing m_cachedText.
    connect(this, &EmbeddedWebView::loadFinished, this, [this](bool) {
        QPointer<SimplePartWidget> guard(this);
        page()->toPlainText([guard](const QString &text) {
            if (guard)
                guard->m_cachedText = text;
        });
    });

    QUrl url;
    url.setScheme(QStringLiteral("trojita-imap"));
    url.setHost(QStringLiteral("msg"));
    url.setPath(partIndex.data(Imap::Mailbox::RolePartPathToPart).toString());
    if (partIndex.data(Imap::Mailbox::RolePartMimeType).toString() == QLatin1String("text/plain")) {
        if (partIndex.data(Imap::Mailbox::RolePartOctets).toULongLong() < 100 * 1024) {
            connect(this, &EmbeddedWebView::loadFinished, this, &SimplePartWidget::slotMarkupPlainText);
        } else {
            // Very large plain-text parts are loaded as a raw text/plain resource
            // (rather than converted to HTML) to avoid the cost of formatting, and
            // pinned to a fixed monospace column. Unlike WebKit, QtWebEngine exposes
            // no user-stylesheet hook and renders text/plain in its own document, so
            // we cannot restyle it. The old pre{...} rule was injected only into
            // text/html parts via the profile-shared scheme handler, so it never
            // reached this part and merely leaked into unrelated HTML parts of the
            // same message -- hence it is intentionally not applied here.
            QFont font(QFontDatabase::systemFont(QFontDatabase::FixedFont));
            setStaticWidth(QFontMetrics(font).maxWidth()*90);
            page()->settings()->setFontFamily(QWebEngineSettings::StandardFont, font.family());
        }
    }
    load(url);

    m_savePart = new QAction(UiUtils::loadIcon(QStringLiteral("document-save")), tr("Save this message part..."), this);
    connect(m_savePart, &QAction::triggered, this, &SimplePartWidget::slotDownloadPart);
    this->addAction(m_savePart);

    m_saveMessage = new QAction(UiUtils::loadIcon(QStringLiteral("document-save-all")), tr("Save whole message..."), this);
    connect(m_saveMessage, &QAction::triggered, this, &SimplePartWidget::slotDownloadMessage);
    this->addAction(m_saveMessage);

    m_findAction = new QAction(UiUtils::loadIcon(QStringLiteral("edit-find")), tr("Search..."), this);
    connect(m_findAction, &QAction::triggered, this, &SimplePartWidget::searchDialogRequested);

    m_copyMail = new QAction(UiUtils::loadIcon(QStringLiteral("edit-copy")), tr("Copy e-mail address"), this);
    connect(m_copyMail, &QAction::triggered, this, [this](){
        QGuiApplication::clipboard()->setText(m_copyMail->data().toString());
    });
    this->addAction(m_copyMail);

    setContextMenuPolicy(Qt::CustomContextMenu);

    // Historically this widget was also used for showing the message source and the raw headers, and those two
    // callers passed no messageView. They are plain QPlainTextEdit-based widgets these days, so in practice a
    // messageView is always available. The null checks are kept defensively; note that the search and download
    // code paths below dereference m_messageView unconditionally.
    if (m_messageView) {
        connect(this, &QWidget::customContextMenuRequested, m_messageView, &MessageView::partContextMenuRequested);
        // The targets expect the sender() of the signal to be a SimplePartWidget, not a QWebEnginePage,
        // which means we have to do this indirection. QWebEnginePage::linkHovered
        // carries only the URL; the image download is triggered from the context
        // menu (see buildContextMenu) instead of a page-level download signal.
        connect(page(), &QWebEnginePage::linkHovered, this, [this](const QString &url) {
            emit linkHovered(url, QString(), QString());
        });
        connect(this, &SimplePartWidget::linkHovered, m_messageView, &MessageView::partLinkHovered);

        installEventFilter(m_messageView);
    }
}

void SimplePartWidget::slotMarkupPlainText()
{
    // NOTICE "single shot", we get a recursion otherwise!
    disconnect(this, &EmbeddedWebView::loadFinished, this, &SimplePartWidget::slotMarkupPlainText);

    // If there's no data, don't try to "fix it up"
    if (!m_partIndex.isValid() || !m_partIndex.data(Imap::Mailbox::RoleIsFetched).toBool())
        return;

    QPalette palette = QApplication::palette();

    // Use the active colour scheme's resolved background/foreground (m_bgColor /
    // m_fgColor, set by addCustomStylesheet) so the plain-text view honours the
    // System / Adjusted / Black-on-white choice; keep the palette's link colours.
    setHtml(UiUtils::htmlizedTextPart(m_partIndex, QFontDatabase::systemFont(QFontDatabase::FixedFont),
                                      m_bgColor, m_fgColor,
                                      palette.link().color(), palette.linkVisited().color()));
}

void SimplePartWidget::slotFileNameRequested(QString *fileName)
{
    *fileName = QFileDialog::getSaveFileName(this, tr("Save Attachment"),
                *fileName, QString(),
                0, QFileDialog::HideNameFilterDetails
                                            );
}

QString SimplePartWidget::quoteMe() const
{
    const QString selection = page()->selectedText();
    if (!selection.isEmpty())
        return selection;

    // m_cachedText is populated asynchronously by page()->toPlainText() once the
    // view has loaded. Replying/forwarding right after opening a message can beat
    // that callback, which would otherwise lose the quoted body. Fall back to the
    // model's already-decoded text so a quote is still produced.
    if (m_cachedText.isEmpty() && m_partIndex.isValid()
            && m_partIndex.data(Imap::Mailbox::RoleIsFetched).toBool()) {
        const QString mimeType = m_partIndex.data(Imap::Mailbox::RolePartMimeType).toString();
        const QString text = m_partIndex.data(Imap::Mailbox::RolePartUnicodeText).toString();
        if (mimeType == QLatin1String("text/plain")) {
            // The decoded text is exactly what would be quoted anyway.
            return text;
        } else if (mimeType == QLatin1String("text/html")) {
            // Strip the markup to plain text, mirroring what page()->toPlainText()
            // would eventually yield for an HTML-only message.
            QTextDocument doc;
            doc.setHtml(text);
            return doc.toPlainText();
        }
    }

    return m_cachedText;
}

void SimplePartWidget::reloadContents()
{
    EmbeddedWebView::reload();
}

const auto zoomConstant = 1.1;

void SimplePartWidget::zoomIn()
{
    setZoomFactor(zoomFactor() * zoomConstant);
    constrainSize();
}

void SimplePartWidget::zoomOut()
{
    setZoomFactor(zoomFactor() / zoomConstant);
    constrainSize();
}

void SimplePartWidget::zoomOriginal()
{
    setZoomFactor(1);
    constrainSize();
}

bool SimplePartWidget::searchDialogRequested()
{
    m_messageView->triggerSearchDialogBy(this);
    return true;
}

void SimplePartWidget::buildContextMenu(const QPoint &point, QMenu &menu) const
{
    menu.addAction(m_findAction);
    auto a = pageAction(QWebEnginePage::Copy);
    a->setIcon(UiUtils::loadIcon(QStringLiteral("edit-copy")));
    menu.addAction(a);
    a = pageAction(QWebEnginePage::SelectAll);
    a->setIcon(UiUtils::loadIcon(QStringLiteral("edit-select-all")));
    menu.addAction(a);

    // Determine what was clicked. QtWebEngine has no synchronous hit-test; it
    // exposes the context of the current menu event via lastContextMenuRequest().
    Q_UNUSED(point);
    QUrl linkUrl, imageUrl;
    if (auto *ctx = lastContextMenuRequest()) {
        linkUrl = ctx->linkUrl();
        if (ctx->mediaType() == QWebEngineContextMenuRequest::MediaTypeImage)
            imageUrl = ctx->mediaUrl();
    }

    if (!linkUrl.isEmpty()) {
        menu.addSeparator();
        auto oneMail = Composer::extractOneMailAddress(linkUrl);
        if (!oneMail.isEmpty()) {
            a = m_copyMail;
            a->setData(oneMail);
        } else {
            a = pageAction(QWebEnginePage::CopyLinkToClipboard);
            a->setIcon(UiUtils::loadIcon(QStringLiteral("edit-copy")));
        }
        menu.addAction(a);
    }
    menu.addSeparator();
    menu.addAction(m_savePart);
    menu.addAction(m_saveMessage);
    if (!imageUrl.isEmpty()) {
        // Route through our own downloader (the WebEngine profile download path
        // is not wired up); reuse the existing image-download slot.
        auto *dl = new QAction(UiUtils::loadIcon(QStringLiteral("download")), tr("Save Image..."), &menu);
        const QUrl img = imageUrl;
        connect(dl, &QAction::triggered, this, [this, img]() {
            const_cast<SimplePartWidget*>(this)->slotDownloadImage(QNetworkRequest(img));
        });
        menu.addAction(dl);
    }
    menu.addSeparator();
    QMenu *colorSchemeMenu = menu.addMenu(UiUtils::loadIcon(QStringLiteral("colorneg")), tr("Color scheme"));
    QActionGroup *ag = new QActionGroup(colorSchemeMenu);
    for (auto item: supportedColorSchemes()) {
        QAction *a = colorSchemeMenu->addAction(item.second);
        connect(a, &QAction::triggered, this, [this, item](){
           const_cast<SimplePartWidget*>(this)->changeColorScheme(item.first);
        });
        a->setCheckable(true);
        if (item.first == m_colorScheme) {
            a->setChecked(true);
        }
        a->setActionGroup(ag);
    }

    auto zoomMenu = menu.addMenu(UiUtils::loadIcon(QStringLiteral("zoom")), tr("Zoom"));
    if (m_messageView) {
        zoomMenu->addAction(m_messageView->m_zoomIn);
        zoomMenu->addAction(m_messageView->m_zoomOut);
        zoomMenu->addAction(m_messageView->m_zoomOriginal);
    } else {
        auto zoomIn = zoomMenu->addAction(UiUtils::loadIcon(QStringLiteral("zoom-in")), tr("Zoom In"));
        zoomIn->setShortcut(QKeySequence::ZoomIn);
        connect(zoomIn, &QAction::triggered, this, &SimplePartWidget::zoomIn);

        auto zoomOut = zoomMenu->addAction(UiUtils::loadIcon(QStringLiteral("zoom-out")), tr("Zoom Out"));
        zoomOut->setShortcut(QKeySequence::ZoomOut);
        connect(zoomOut, &QAction::triggered, this, &SimplePartWidget::zoomOut);

        auto zoomOriginal = zoomMenu->addAction(UiUtils::loadIcon(QStringLiteral("zoom-original")), tr("Original Size"));
        connect(zoomOriginal, &QAction::triggered, this, &SimplePartWidget::zoomOriginal);
    }
}

void SimplePartWidget::slotDownloadPart()
{
    Imap::Network::FileDownloadManager *manager = new Imap::Network::FileDownloadManager(this, m_netAccessManager, m_partIndex);
    connect(manager, &Imap::Network::FileDownloadManager::fileNameRequested, this, &SimplePartWidget::slotFileNameRequested);
    connect(manager, &Imap::Network::FileDownloadManager::transferError, m_messageView, &MessageView::transferError);
    connect(manager, &Imap::Network::FileDownloadManager::transferError, manager, &QObject::deleteLater);
    connect(manager, &Imap::Network::FileDownloadManager::succeeded, manager, &QObject::deleteLater);
    manager->downloadPart();
}

void SimplePartWidget::slotDownloadMessage()
{
    QModelIndex index = m_partIndex.data(Imap::Mailbox::RolePartMessageIndex).toModelIndex();
    Imap::Network::FileDownloadManager *manager = new Imap::Network::FileDownloadManager(this, m_netAccessManager, index);
    connect(manager, &Imap::Network::FileDownloadManager::fileNameRequested, this, &SimplePartWidget::slotFileNameRequested);
    connect(manager, &Imap::Network::FileDownloadManager::transferError, m_messageView, &MessageView::transferError);
    connect(manager, &Imap::Network::FileDownloadManager::transferError, manager, &QObject::deleteLater);
    connect(manager, &Imap::Network::FileDownloadManager::succeeded, manager, &QObject::deleteLater);
    manager->downloadMessage();
}

void SimplePartWidget::slotDownloadImage(const QNetworkRequest &req)
{
    Imap::Network::FileDownloadManager *manager = new Imap::Network::FileDownloadManager(this, m_netAccessManager, req.url(), m_partIndex.parent());
    connect(manager, &Imap::Network::FileDownloadManager::fileNameRequested, this, &SimplePartWidget::slotFileNameRequested);
    connect(manager, &Imap::Network::FileDownloadManager::transferError, m_messageView, &MessageView::transferError);
    connect(manager, &Imap::Network::FileDownloadManager::transferError, manager, &QObject::deleteLater);
    connect(manager, &Imap::Network::FileDownloadManager::succeeded, manager, &QObject::deleteLater);
    manager->downloadPart();
}

}

