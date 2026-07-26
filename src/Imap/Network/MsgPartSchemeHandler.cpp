/* Copyright (C) 2026 Dmytro Sinina <dmitry.s@yeti-switch.org>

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
#include <QBuffer>
#include <QDebug>
#include <QTimer>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlRequestJob>

#include "MsgPartSchemeHandler.h"
#include "MsgPartNetAccessManager.h"
#include "Imap/Model/ItemRoles.h"

namespace Imap
{
namespace Network
{

/** @short Does @p idx fall inside the [topLeft, bottomRight] block of a
    dataChanged() signal? Qt may coalesce several indexes into one signal, so a
    plain topLeft == idx test can miss the update we are waiting for. */
static bool indexInDataChangedRange(const QModelIndex &idx, const QModelIndex &topLeft, const QModelIndex &bottomRight)
{
    return idx.isValid()
            && topLeft.model() == idx.model()
            && topLeft.parent() == idx.parent()
            && topLeft.row() <= idx.row() && idx.row() <= bottomRight.row()
            && topLeft.column() <= idx.column() && idx.column() <= bottomRight.column();
}

MsgPartSchemeHandler::MsgPartSchemeHandler(MsgPartNetAccessManager *nam, QObject *parent):
    QWebEngineUrlSchemeHandler(parent), m_nam(nam)
{
}

void MsgPartSchemeHandler::setBodyStyle(const QString &cssRules)
{
    m_bodyStyle = cssRules;
}

void MsgPartSchemeHandler::requestStarted(QWebEngineUrlRequestJob *job)
{
    // Unlike QWebEngineUrlRequestInterceptor (which may run on QtWebEngine's I/O
    // thread -- see ExternalContentInterceptor and MsgPartNetAccessManager), a
    // QWebEngineUrlSchemeHandler's requestStarted() is always invoked on the GUI
    // thread, the same thread the IMAP model and setBodyStyle() live on. It is
    // therefore safe to read the model (modelMessage()/pathToPart()/part data) and
    // m_bodyStyle directly here without synchronisation; the QWebEngineUrlRequestJob
    // and its reply device are likewise GUI-thread objects.
    const QModelIndex message = m_nam->modelMessage();
    if (!message.isValid()) {
        // The message got removed in the meanwhile
        job->fail(QWebEngineUrlRequestJob::RequestFailed);
        return;
    }

    const QUrl url = job->requestUrl();
    QModelIndex part;

    if (url.scheme() == QLatin1String("trojita-imap") && url.host() == QLatin1String("msg")) {
        // Internal Trojita reference
        part = MsgPartNetAccessManager::pathToPart(message, url.path().toUtf8());
    } else if (url.scheme() == QLatin1String("cid")) {
        // The cid: scheme for cross-part references
        QByteArray cid = url.path().toUtf8();
        if (!cid.startsWith("<"))
            cid = QByteArray("<") + cid;
        if (!cid.endsWith(">"))
            cid += ">";
        part = MsgPartNetAccessManager::cidToPart(message, cid);
    } else {
        qDebug() << "MsgPartSchemeHandler: unsupported URL" << url;
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }

    if (!part.isValid()) {
        qDebug() << "MsgPartSchemeHandler: no such part" << url;
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }

    // The reply parents itself to the job and self-destructs once served.
    new MsgPartWebEngineReply(job, part, m_nam, m_bodyStyle);
}

MsgPartWebEngineReply::MsgPartWebEngineReply(QWebEngineUrlRequestJob *job, const QPersistentModelIndex &part,
                                             MsgPartNetAccessManager *nam, const QString &bodyStyle):
    QObject(job), m_job(job), m_part(part), m_nam(nam), m_bodyStyle(bodyStyle), m_done(false)
{
    // Deliver whenever the data for this part arrives.
    connect(m_part.model(), &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &topLeft, const QModelIndex &bottomRight) {
                if (indexInDataChangedRange(m_part, topLeft, bottomRight))
                    trySend();
            });

    // We have to ask for contents before we check whether it's already fetched.
    m_part.data(Imap::Mailbox::RolePartData);

    // The part data might already be available or already unavailable.
    QTimer::singleShot(0, this, [this]() { trySend(); });
}

void MsgPartWebEngineReply::trySend()
{
    if (m_done)
        return;
    if (!m_job) {
        // The job was aborted and destroyed; nothing left to do.
        m_done = true;
        deleteLater();
        return;
    }

    if (!m_part.isValid()) {
        m_done = true;
        m_job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        deleteLater();
        return;
    }

    if (m_part.data(Mailbox::RoleIsUnavailable).toBool()) {
        // Rather than a blank page, show a short notice (the common cause is
        // being offline with the part not present in the local cache).
        const bool offline = m_part.data(Mailbox::RoleIsNetworkOffline).toBool();
        const QString msg = offline
                ? tr("This message part is not available offline. Switch to online mode and reopen the message.")
                : tr("This message part could not be downloaded.");
        auto *device = new QBuffer(m_job);
        device->setData(QStringLiteral("<div style=\"font-family:sans-serif;color:gray;padding:1ex\">%1</div>")
                        .arg(msg.toHtmlEscaped()).toUtf8());
        device->open(QIODevice::ReadOnly);
        m_done = true;
        m_job->reply(QByteArrayLiteral("text/html; charset=utf-8"), device);
        deleteLater();
        return;
    }

    if (!m_part.data(Mailbox::RoleIsFetched).toBool())
        return; // keep waiting for dataChanged

    QString mimeType = m_nam->translateToSupportedMimeType(m_part.data(Mailbox::RolePartMimeType).toString());
    const QString charset = m_part.data(Mailbox::RolePartCharset).toString();
    QByteArray contentType;
    if (mimeType.startsWith(QLatin1String("text/")) && !charset.isEmpty())
        contentType = QStringLiteral("%1; charset=%2").arg(mimeType, charset).toUtf8();
    else
        contentType = mimeType.toUtf8();

    QByteArray *bufferPtr = m_part.data(Mailbox::RolePartBufferPtr).value<QByteArray *>();
    if (!bufferPtr) {
        // A fetched part must expose its backing buffer (TreeItemPart::dataPtr()
        // always returns &m_data, and MsgPartNetworkReply asserts the same). If it
        // is somehow missing, fail the request clearly rather than serving an empty
        // (or, for HTML, a <style>-only) body.
        qDebug() << "MsgPartSchemeHandler: fetched part has no data buffer" << m_part.data(Mailbox::RolePartPathToPart);
        m_done = true;
        m_job->fail(QWebEngineUrlRequestJob::RequestFailed);
        deleteLater();
        return;
    }

    auto *device = new QBuffer(m_job);

    const bool injectStyle = !m_bodyStyle.isEmpty()
            && mimeType.compare(QLatin1String("text/html"), Qt::CaseInsensitive) == 0;
    if (injectStyle) {
        // Apply the message colour scheme to HTML mail. QtWebEngine has no
        // user-stylesheet API, so we prepend a <style> block (the browser hoists
        // it into an implicit <head>); the message's own CSS can still override
        // it, except for the "forced" scheme which uses !important (see
        // EmbeddedWebView). This is the only case that needs a private copy.
        QByteArray data = QStringLiteral("<style type=\"text/css\">%1</style>\n").arg(m_bodyStyle).toUtf8();
        data.append(*bufferPtr);
        device->setData(data);
    } else {
        // Stream the model's buffer directly without copying (the part outlives
        // the read), the way MsgPartNetworkReply does for the WebKit backend.
        device->setBuffer(bufferPtr);
    }
    device->open(QIODevice::ReadOnly);

    m_done = true;
    m_job->reply(contentType, device);
    deleteLater();
}

ExternalContentInterceptor::ExternalContentInterceptor(MsgPartNetAccessManager *nam, QObject *parent):
    QWebEngineUrlRequestInterceptor(parent), m_nam(nam)
{
}

void ExternalContentInterceptor::interceptRequest(QWebEngineUrlRequestInfo &info)
{
    const QString scheme = info.requestUrl().scheme();

    // Our own inline content and harmless local schemes are always allowed. This
    // also covers the legitimate top-level document load (the message is loaded
    // via trojita-imap:, and setHtml() uses an empty/about: base URL), so we do
    // NOT need to (and must not) blanket-exempt main-frame navigations: doing so
    // would let message content trigger a top-level navigation to http(s) (e.g.
    // via <meta http-equiv="refresh"> or a redirect) and phone home even when
    // external content is disabled.
    if (scheme.isEmpty() || scheme == QLatin1String("cid") || scheme == QLatin1String("trojita-imap")
        || scheme == QLatin1String("data") || scheme == QLatin1String("about")) {
        return;
    }

    if (scheme == QLatin1String("http") || scheme == QLatin1String("https")) {
        if (m_nam->areExternalsEnabled())
            return;
        info.block(true);
        // Drive the existing "external elements were suppressed" banner.
        m_nam->emitRequestingExternal(info.requestUrl());
        return;
    }

    // Anything else is forbidden per policy.
    info.block(true);
}

}
}
