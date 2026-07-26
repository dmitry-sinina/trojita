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
#ifndef MSGPARTSCHEMEHANDLER_H
#define MSGPARTSCHEMEHANDLER_H

#include <QPersistentModelIndex>
#include <QPointer>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlSchemeHandler>

class QWebEngineUrlRequestJob;

namespace Imap
{
namespace Network
{

class MsgPartNetAccessManager;

/** @short Serve a message's MIME parts to a QWebEngineView via custom URL schemes

This is the QtWebEngine counterpart of MsgPartNetAccessManager's rendering duty.
QtWebEngine does not use QNetworkAccessManager, so inline body parts referenced
through the trojita-imap: and cid: schemes are served here instead. External
(http/https) content is *not* handled by this class; that policy lives in the
QWebEngineUrlRequestInterceptor.

The class must be registered on a QWebEngineProfile via installUrlSchemeHandler()
for each scheme it serves. The schemes themselves have to be registered globally
(QWebEngineUrlScheme::registerScheme) before the QApplication is constructed.
*/
class MsgPartSchemeHandler : public QWebEngineUrlSchemeHandler
{
    Q_OBJECT
public:
    explicit MsgPartSchemeHandler(MsgPartNetAccessManager *nam, QObject *parent = nullptr);
    void requestStarted(QWebEngineUrlRequestJob *job) override;

    /** @short CSS rules injected as a leading <style> into served text/html parts.

    QtWebEngine has no user-stylesheet API, so this is how the message colour
    scheme is applied to HTML mail (see Gui::EmbeddedWebView). */
    void setBodyStyle(const QString &cssRules);

private:
    // The message being rendered is read live from the NAM, so a single
    // nam->setModelMessage() drives both the download path and rendering.
    MsgPartNetAccessManager *m_nam;
    QString m_bodyStyle;

    MsgPartSchemeHandler(const MsgPartSchemeHandler &); // don't implement
    MsgPartSchemeHandler &operator=(const MsgPartSchemeHandler &); // don't implement
};

/** @short Default-deny gate for external (http/https) content, the QtWebEngine
    counterpart of the policy check in MsgPartNetAccessManager::createRequest.

Unlike the WebKit NAM, this interceptor is a single mandatory chokepoint that
sees every subresource request the page makes. Our own cid:/trojita-imap:/data:
schemes are allowed; http(s) is blocked unless the user opted in (tracked on the
NAM), in which case nothing is blocked; everything else is denied. Blocked
external requests trigger the NAM's requestingExternal() signal so the existing
"external elements suppressed" banner keeps working unchanged. */
class ExternalContentInterceptor : public QWebEngineUrlRequestInterceptor
{
    Q_OBJECT
public:
    explicit ExternalContentInterceptor(MsgPartNetAccessManager *nam, QObject *parent = nullptr);
    void interceptRequest(QWebEngineUrlRequestInfo &info) override;

private:
    MsgPartNetAccessManager *m_nam;

    ExternalContentInterceptor(const ExternalContentInterceptor &); // don't implement
    ExternalContentInterceptor &operator=(const ExternalContentInterceptor &); // don't implement
};

/** @short A single, possibly-asynchronous reply for one QWebEngineUrlRequestJob

Mirrors MsgPartNetworkReply: the referenced MIME part might not be fetched yet,
so we ask for its contents, listen for the model's dataChanged, and only then
hand the bytes to the job. The object parents itself to the job so it is cleaned
up if the request is aborted (e.g. the page navigates away).
*/
class MsgPartWebEngineReply : public QObject
{
    Q_OBJECT
public:
    MsgPartWebEngineReply(QWebEngineUrlRequestJob *job, const QPersistentModelIndex &part,
                          MsgPartNetAccessManager *nam, const QString &bodyStyle);

private:
    void trySend();

    QPointer<QWebEngineUrlRequestJob> m_job;
    QPersistentModelIndex m_part;
    MsgPartNetAccessManager *m_nam;
    QString m_bodyStyle;
    bool m_done;
};

}
}
#endif // MSGPARTSCHEMEHANDLER_H
