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

#include <QSettings>

#include "Common/AccountSettings.h"
#include "Common/SettingsNames.h"
#include "Imap/Model/AccountsManager.h"
#include "Imap/Model/ImapAccess.h"
#include "Imap/Model/Utils.h"
#include "Plugins/PasswordPlugin.h"
#include "Plugins/PluginManager.h"

namespace Imap {

AccountsManager::AccountsManager(QObject *parent, QSettings *settings, Plugins::PluginManager *pluginManager,
                                 const QString &legacyAccountId)
    : QObject(parent)
    , m_settings(settings)
    , m_pluginManager(pluginManager)
{
    Q_ASSERT(m_settings);

    QStringList ids = registeredIds();
    // An *absent* registry means this configuration predates it, so an account has to
    // be built to run the migration. An empty but *present* one means the user deleted
    // every account, which must survive a restart -- distinguishing the two by
    // emptiness alone would silently recreate what they just removed.
    // Gate on the schema version rather than on whether accounts.list is present:
    // QSettings does not reliably distinguish a key with an empty value from a missing
    // one, and "the user deleted every account" has to survive a restart.
    const bool registryExists =
            m_settings->value(Common::SettingsNames::accountsSchemaVersion, 0).toInt() >= 3;
    if (!registryExists) {
        // Nothing registered yet: either a brand new profile, or a configuration
        // written before the registry existed. Constructing the account runs the
        // migration ladder, whose last rung records it -- so build it first and read
        // the registry back afterwards rather than guessing here.
        auto *first = new ImapAccess(this, m_settings, m_pluginManager, legacyAccountId);
        m_accounts.append(first);

        ids = registeredIds();
        if (ids.isEmpty()) {
            // The ladder declined to write, which happens when the settings come from
            // a newer Trojita. Keep the account usable without touching the registry.
            qDebug() << "AccountsManager: no account registry and the migration left it alone";
        }
        return;
    }

    for (const auto &accountId : ids) {
        m_accounts.append(new ImapAccess(this, m_settings, m_pluginManager, accountId));
    }
}

int AccountsManager::accountCount() const
{
    return m_accounts.size();
}

QStringList AccountsManager::accountIds() const
{
    QStringList res;
    res.reserve(m_accounts.size());
    for (const auto *account : m_accounts)
        res.append(account->settings()->accountId());
    return res;
}

ImapAccess *AccountsManager::accountAt(int index) const
{
    return index >= 0 && index < m_accounts.size() ? m_accounts.at(index) : nullptr;
}

ImapAccess *AccountsManager::accountById(const QString &accountId) const
{
    for (auto *account : m_accounts) {
        if (account->settings()->accountId() == accountId)
            return account;
    }
    return nullptr;
}

QString AccountsManager::displayName(const QString &accountId) const
{
    auto *account = accountById(accountId);
    if (!account)
        return QString();

    const QString stored = account->settings()->value(Common::SettingsNames::accountDisplayName).toString();
    if (!stored.isEmpty())
        return stored;

    // Never invented and stored behind the user's back: an account which was never
    // named shows something recognisable, and starts showing its real name the moment
    // one is set.
    const QString user = account->username();
    const QString server = account->server();
    if (!user.isEmpty() && !server.isEmpty())
        return user + QLatin1Char('@') + server;
    if (!server.isEmpty())
        return server;
    return accountId;
}

void AccountsManager::setDisplayName(const QString &accountId, const QString &displayName)
{
    auto *account = accountById(accountId);
    if (!account)
        return;
    account->settings()->setValue(Common::SettingsNames::accountDisplayName, displayName);
    emit displayNameChanged(accountId);
}

QString AccountsManager::unusedAccountId() const
{
    // Ids are permanent: one names a cache directory and an entry in the password
    // store, and removing either can fail, so never hand the same id out twice.
    const QStringList taken = registeredIds();
    int next = m_settings->value(Common::SettingsNames::accountsNextId, 0).toInt();
    QString candidate;
    do {
        candidate = QStringLiteral("account-%1").arg(next);
        ++next;
    } while (taken.contains(candidate));
    m_settings->setValue(Common::SettingsNames::accountsNextId, next);
    return candidate;
}

ImapAccess *AccountsManager::addAccount(const QString &displayName)
{
    const QString accountId = unusedAccountId();
    auto *account = new ImapAccess(this, m_settings, m_pluginManager, accountId);
    m_accounts.append(account);

    if (!displayName.isEmpty())
        account->settings()->setValue(Common::SettingsNames::accountDisplayName, displayName);

    setRegisteredIds(accountIds());
    emit accountAdded(accountId);
    return account;
}

bool AccountsManager::removeAccount(const QString &accountId)
{
    auto *account = accountById(accountId);
    if (!account)
        return false;
    emit accountAboutToBeRemoved(accountId);

    const QString cacheDir = account->cacheDirectory();
    forgetStoredPasswords(accountId);

    m_accounts.removeOne(account);
    delete account;

    // Whole group, so nothing of this account is left to be picked up by an account
    // which is later given the same id by hand.
    m_settings->remove(Common::AccountSettings::groupFor(accountId));
    setRegisteredIds(accountIds());
    m_settings->sync();

    if (!cacheDir.isEmpty() && !Imap::removeRecursively(cacheDir)) {
        // Not fatal: the account is gone as far as the application is concerned, and
        // what is left behind is a regenerable cache.
        qDebug() << "AccountsManager: could not remove the cache directory" << cacheDir;
    }

    emit accountRemoved(accountId);
    return true;
}

void AccountsManager::forgetStoredPasswords(const QString &accountId)
{
    auto *plugin = m_pluginManager ? m_pluginManager->password() : nullptr;
    if (!plugin)
        return;
    // Both of the account types PasswordWatcher ever uses; the jobs delete themselves
    // and a failure here is only worth a log line, since the account is going away
    // whether or not its password could be dropped.
    for (const auto &accountType : {QStringLiteral("imap"), QStringLiteral("smtp")}) {
        if (auto *job = plugin->deletePassword(accountId, accountType)) {
            job->setAutoDelete(true);
            job->start();
        }
    }
}

QStringList AccountsManager::registeredIds() const
{
    QStringList res = m_settings->value(Common::SettingsNames::accountsList).toStringList();
    // An empty "accounts.list=" reads back as a list holding one empty string rather
    // than an empty list, which would otherwise be built into a nameless account --
    // and a nameless account normalises to account-0, silently resurrecting the one
    // the user just deleted.
    res.removeAll(QString());
    return res;
}

void AccountsManager::setRegisteredIds(const QStringList &ids)
{
    m_settings->setValue(Common::SettingsNames::accountsList, ids);
}

}
