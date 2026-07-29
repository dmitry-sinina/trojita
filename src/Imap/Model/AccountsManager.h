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

#ifndef TROJITA_ACCOUNTSMANAGER_H
#define TROJITA_ACCOUNTSMANAGER_H

#include <QList>
#include <QObject>
#include <QStringList>

class QSettings;

namespace Plugins {
class PluginManager;
}

namespace Imap {

class ImapAccess;

/** @short The set of configured accounts

Owns one ImapAccess per account and keeps the registry of which accounts exist in
sync with it. Account ids are stable and opaque; the user-visible name is separate
and renameable, so that renaming an account never orphans its cache directory, its
settings group or its entry in the password store.
*/
class AccountsManager : public QObject
{
    Q_OBJECT
public:
    /** @short Load every configured account

    @p legacyAccountId is the id to fall back on when the registry does not exist
    yet, i.e. for a configuration written before multi-account support -- the
    profile name, or an empty string for the default profile.
    */
    AccountsManager(QObject *parent, QSettings *settings, Plugins::PluginManager *pluginManager,
                    const QString &legacyAccountId);

    int accountCount() const;
    QStringList accountIds() const;
    ImapAccess *accountAt(int index) const;
    ImapAccess *accountById(const QString &accountId) const;

    /** @short The user-visible name, falling back to something recognisable */
    QString displayName(const QString &accountId) const;
    void setDisplayName(const QString &accountId, const QString &displayName);

    /** @short Create a new, still unconfigured account */
    ImapAccess *addAccount(const QString &displayName);

    /** @short Forget an account for good

    Removes its settings, its cache directory and its entries in the password store.
    Removing the last one is allowed: the application runs with no accounts at all,
    showing an empty window until one is added.
    */
    bool removeAccount(const QString &accountId);

signals:
    void accountAdded(const QString &accountId);
    void accountAboutToBeRemoved(const QString &accountId);
    void accountRemoved(const QString &accountId);
    void displayNameChanged(const QString &accountId);

private:
    QStringList registeredIds() const;
    void setRegisteredIds(const QStringList &ids);
    QString unusedAccountId() const;
    void forgetStoredPasswords(const QString &accountId);

    QSettings *m_settings;
    Plugins::PluginManager *m_pluginManager;
    QList<ImapAccess *> m_accounts;
};

}

#endif // TROJITA_ACCOUNTSMANAGER_H
