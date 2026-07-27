/* Copyright (C) 2006 - 2016 Jan Kundrát <jkt@kde.org>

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

#include "Gui/MessageHeadersWidget.h"
#include <QAbstractItemModel>
#include <QAction>
#include <QFontDatabase>
#include <QModelIndex>
#include <QPlainTextEdit>
#include <QVBoxLayout>
#include "Gui/PlainTextFindBar.h"
#include "Imap/Model/ItemRoles.h"
#include "Imap/Model/MailboxTree.h"
#include "Imap/Network/MsgPartNetAccessManager.h"
#include "UiUtils/IconLoader.h"

namespace Gui {

MessageHeadersWidget::MessageHeadersWidget(QWidget *parent, const QModelIndex &messageIndex)
    : QWidget(parent)
    , m_widget(new QPlainTextEdit(this))
{
    setWindowIcon(UiUtils::loadIcon(QStringLiteral("text-x-hex")));
    //: Translators: %1 is the UID of a message (a number) and %2 is the name of a mailbox.
    setWindowTitle(tr("Message headers of UID %1 in %2").arg(
                       QString::number(messageIndex.data(Imap::Mailbox::RoleMessageUid).toUInt()),
                       messageIndex.parent().parent().data(Imap::Mailbox::RoleMailboxName).toString()
                       ));
    Q_ASSERT(messageIndex.isValid());

    m_widget->setReadOnly(true);
    m_widget->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    // The raw headers are just the HEADER part of the message. Resolve it and
    // wait (if necessary) for its contents to be fetched, then show the text.
    m_headerPart = Imap::Network::MsgPartNetAccessManager::pathToPart(messageIndex, QByteArrayLiteral("/HEADER"));
    if (m_headerPart.isValid()) {
        connect(m_headerPart.model(), &QAbstractItemModel::dataChanged, this,
                [this](const QModelIndex &topLeft, const QModelIndex &bottomRight) {
                    // dataChanged() may cover a range of indexes, so check whether
                    // m_headerPart lies within [topLeft, bottomRight] rather than
                    // only reacting to an exact topLeft match -- otherwise the
                    // window can stay stuck on "Loading..." after the data arrives.
                    if (m_headerPart.isValid()
                            && topLeft.model() == m_headerPart.model()
                            && topLeft.parent() == m_headerPart.parent()
                            && topLeft.row() <= m_headerPart.row() && m_headerPart.row() <= bottomRight.row()
                            && topLeft.column() <= m_headerPart.column() && m_headerPart.column() <= bottomRight.column())
                        updateText();
                });
        m_headerPart.data(Imap::Mailbox::RolePartData); // trigger the fetch
    }
    // Always update once, even when the HEADER part could not be resolved, so the
    // window shows an explicit "not available" message (updateText() handles the
    // invalid case) instead of staying blank.
    updateText();

    auto findBar = new PlainTextFindBar(m_widget, this);
    auto find = new QAction(UiUtils::loadIcon(QStringLiteral("edit-find")), tr("Search..."), this);
    find->setShortcut(tr("Ctrl+F"));
    connect(find, &QAction::triggered, findBar, &PlainTextFindBar::activate);
    addAction(find);

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_widget, 1);
    layout->addWidget(findBar);
    setLayout(layout);

    resize(600, 500);
}

void MessageHeadersWidget::updateText()
{
    if (!m_headerPart.isValid()) {
        m_widget->setPlainText(tr("Message headers are not available."));
        return;
    }
    if (m_headerPart.data(Imap::Mailbox::RoleIsUnavailable).toBool()) {
        m_widget->setPlainText(m_headerPart.data(Imap::Mailbox::RoleIsNetworkOffline).toBool()
                                   ? tr("Message headers are not available offline.")
                                   : tr("Message headers could not be downloaded."));
        return;
    }
    if (!m_headerPart.data(Imap::Mailbox::RoleIsFetched).toBool()) {
        // Give the user feedback instead of a blank window while the fetch runs.
        m_widget->setPlainText(tr("Loading..."));
        return;
    }
    // Raw header bytes are not guaranteed to be UTF-8; decode losslessly as
    // Latin-1 (byte -> code point) so non-UTF-8 octets are shown verbatim.
    m_widget->setPlainText(QString::fromLatin1(m_headerPart.data(Imap::Mailbox::RolePartData).toByteArray()));
}

}
