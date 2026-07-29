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

#ifndef COMMON_ACCOUNTSETTINGS_H
#define COMMON_ACCOUNTSETTINGS_H

#include <QSettings>
#include <QString>
#include <QVariant>

namespace Common {

/** @short A view of a QSettings restricted to the keys of one account

Everything an account owns lives below "accounts/<accountId>/", so that two
accounts can each have their own imap.host, their own Sent folder and their own
set of unfolded mailboxes. The API is deliberately the subset of QSettings which
the account-scoped code actually uses, so those call sites read the same as they
did when they were handed a QSettings directly.

Note this is a *view*: it neither owns the QSettings nor changes its current
group, which means it is safe to interleave with unscoped access to the same
QSettings object (unlike SettingsCategoryGuard).
*/
class AccountSettings
{
public:
    AccountSettings(QSettings *settings, const QString &accountId);

    QVariant value(const QString &key, const QVariant &defaultValue = QVariant()) const;
    void setValue(const QString &key, const QVariant &value);
    bool contains(const QString &key) const;
    void remove(const QString &key);

    QString accountId() const;
    /** @short The fully qualified key, e.g. "accounts/account-0/imap.host" */
    QString absoluteKey(const QString &key) const;

    /** @short The underlying settings, for keys which belong to the application

    Anything reached through here is shared by every account, so use it only for
    genuinely global settings such as the sender identities or the GUI layout.
    */
    QSettings *globalSettings() const;

    /** @short The group prefix of an account, without a trailing separator */
    static QString groupFor(const QString &accountId);

private:
    QSettings *m_settings;
    QString m_accountId;
    QString m_prefix;
};

}

#endif // COMMON_ACCOUNTSETTINGS_H
