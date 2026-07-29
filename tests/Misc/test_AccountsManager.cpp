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

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "test_AccountsManager.h"
#include "Common/AccountSettings.h"
#include "Common/SettingsNames.h"
#include "Imap/Model/AccountsManager.h"
#include "Imap/Model/ImapAccess.h"
#include "Plugins/PluginManager.h"

using Common::SettingsNames;

namespace {

/** @short Everything one run of the manager needs, on throwaway storage

QStandardPaths test mode keeps the cache directories the accounts create out of the
developer's real cache. The PluginManager defers loading its plugins to the event
loop, so in a guiless test it stays empty -- which is fine here, since none of this
touches the password store.
*/
class Fixture
{
public:
    Fixture()
        : settings(dir.filePath(QStringLiteral("trojita.ini")), QSettings::IniFormat)
        , plugins(nullptr, &settings, QStringLiteral("plugin/addressbook"),
                  QStringLiteral("plugin/password"), QStringLiteral("plugin/spellchecker"))
    {
    }

    /** @short Build a manager over this fixture's settings, as if the app had started */
    Imap::AccountsManager *makeManager(const QString &legacyAccountId = QString())
    {
        managers.emplace_back(new Imap::AccountsManager(nullptr, &settings, &plugins, legacyAccountId));
        return managers.back().get();
    }

    QTemporaryDir dir;
    QSettings settings;
    Plugins::PluginManager plugins;
    std::vector<std::unique_ptr<Imap::AccountsManager>> managers;
};

}

void AccountsManagerTest::testAdoptsPreRegistryConfiguration()
{
    Fixture f;
    // A configuration from before any of this existed: flat keys, no registry
    f.settings.setValue(SettingsNames::imapHostKey, QStringLiteral("imap.example.org"));
    f.settings.setValue(SettingsNames::imapUserKey, QStringLiteral("jdoe"));

    auto *manager = f.makeManager();

    QCOMPARE(manager->accountCount(), 1);
    QCOMPARE(manager->accountIds(), QStringList({SettingsNames::firstAccountId}));
    // ...and the account came up configured, rather than blank
    QCOMPARE(manager->accountAt(0)->server(), QStringLiteral("imap.example.org"));
    QCOMPARE(manager->accountAt(0)->username(), QStringLiteral("jdoe"));
    QCOMPARE(f.settings.value(SettingsNames::accountsList).toStringList(),
             QStringList({SettingsNames::firstAccountId}));
}

void AccountsManagerTest::testAdoptsProfileConfiguration()
{
    Fixture f;
    // "trojita -p work": ImapAccess uses the profile name as the account id, so the
    // registry has to record that and not the default id
    f.settings.setValue(SettingsNames::imapHostKey, QStringLiteral("imap.example.org"));

    auto *manager = f.makeManager(QStringLiteral("work"));

    QCOMPARE(manager->accountIds(), QStringList({QStringLiteral("work")}));
    QCOMPARE(manager->accountAt(0)->server(), QStringLiteral("imap.example.org"));
}

void AccountsManagerTest::testReloadsRegisteredAccounts()
{
    Fixture f;
    {
        auto *manager = f.makeManager();
        auto *second = manager->addAccount(QStringLiteral("Second"));
        second->setServer(QStringLiteral("imap2.example.org"));
        QCOMPARE(manager->accountCount(), 2);
    }

    // A fresh manager over the same settings, i.e. the next start of the application
    auto *reloaded = f.makeManager();
    QCOMPARE(reloaded->accountCount(), 2);
    QCOMPARE(reloaded->accountIds(),
             QStringList({SettingsNames::firstAccountId, QStringLiteral("account-1")}));
    QCOMPARE(reloaded->accountById(QStringLiteral("account-1"))->server(),
             QStringLiteral("imap2.example.org"));
    QCOMPARE(reloaded->displayName(QStringLiteral("account-1")), QStringLiteral("Second"));
}

void AccountsManagerTest::testAddAccountKeepsSettingsSeparate()
{
    Fixture f;
    auto *manager = f.makeManager();

    manager->accountAt(0)->setServer(QStringLiteral("first.example.org"));
    QSignalSpy added(manager, &Imap::AccountsManager::accountAdded);

    auto *second = manager->addAccount(QStringLiteral("Second"));
    second->setServer(QStringLiteral("second.example.org"));

    QCOMPARE(added.size(), 1);
    QCOMPARE(added.first().at(0).toString(), QStringLiteral("account-1"));

    // The whole point: two accounts, two servers, no bleed
    QCOMPARE(manager->accountAt(0)->server(), QStringLiteral("first.example.org"));
    QCOMPARE(manager->accountAt(1)->server(), QStringLiteral("second.example.org"));
    QCOMPARE(f.settings.value(QStringLiteral("accounts/account-0/") + SettingsNames::imapHostKey).toString(),
             QStringLiteral("first.example.org"));
    QCOMPARE(f.settings.value(QStringLiteral("accounts/account-1/") + SettingsNames::imapHostKey).toString(),
             QStringLiteral("second.example.org"));
}

void AccountsManagerTest::testAddedAccountStartsUnconfigured()
{
    Fixture f;
    auto *manager = f.makeManager();
    auto *first = manager->accountAt(0);
    first->setServer(QStringLiteral("first.example.org"));
    first->setUsername(QStringLiteral("jdoe"));
    first->settings()->setValue(SettingsNames::smtpHostKey, QStringLiteral("smtp.first.example.org"));

    auto *second = manager->addAccount(QStringLiteral("Second"));

    // Nothing is carried over: a fresh account is genuinely empty, so anything which
    // looks like inherited settings is the *UI* still pointing at the previous account
    QVERIFY(second->server().isEmpty());
    QVERIFY(second->username().isEmpty());
    QVERIFY(second->settings()->value(SettingsNames::smtpHostKey).toString().isEmpty());
    QVERIFY(!second->isConfigured());
    QVERIFY(second->settings()->accountId() != first->settings()->accountId());

    // ...and configuring it leaves the first one alone
    second->setServer(QStringLiteral("second.example.org"));
    QCOMPARE(first->server(), QStringLiteral("first.example.org"));
}

void AccountsManagerTest::testAccountIdsAreNeverReused()
{
    Fixture f;
    auto *manager = f.makeManager();

    manager->addAccount(QStringLiteral("Second"));
    QCOMPARE(manager->accountIds().last(), QStringLiteral("account-1"));

    QVERIFY(manager->removeAccount(QStringLiteral("account-1")));
    QCOMPARE(manager->accountCount(), 1);

    // account-1 named a cache directory and a password store entry, and removing
    // either can fail, so the next account must not inherit that name
    manager->addAccount(QStringLiteral("Third"));
    QCOMPARE(manager->accountIds().last(), QStringLiteral("account-2"));
}

void AccountsManagerTest::testRemoveAccount()
{
    Fixture f;
    auto *manager = f.makeManager();
    auto *second = manager->addAccount(QStringLiteral("Second"));
    second->setServer(QStringLiteral("second.example.org"));

    const QString cacheDir = second->cacheDirectory();
    QVERIFY(QDir().mkpath(cacheDir));
    QFile marker(cacheDir + QLatin1String("imap.cache.sqlite"));
    QVERIFY(marker.open(QIODevice::WriteOnly));
    marker.write(QByteArrayLiteral("cache"));
    marker.close();

    QSignalSpy aboutTo(manager, &Imap::AccountsManager::accountAboutToBeRemoved);
    QSignalSpy removed(manager, &Imap::AccountsManager::accountRemoved);

    QVERIFY(manager->removeAccount(QStringLiteral("account-1")));

    QCOMPARE(aboutTo.size(), 1);
    QCOMPARE(removed.size(), 1);
    QCOMPARE(manager->accountCount(), 1);
    QCOMPARE(manager->accountIds(), QStringList({SettingsNames::firstAccountId}));
    QVERIFY(!manager->accountById(QStringLiteral("account-1")));

    // Its settings and its cache are gone, not merely unlisted
    QVERIFY(!f.settings.contains(QStringLiteral("accounts/account-1/") + SettingsNames::imapHostKey));
    QVERIFY(!QFileInfo::exists(cacheDir));

    // ...and the surviving account was not disturbed
    QVERIFY(manager->accountById(SettingsNames::firstAccountId));

    // Removing something which is not there is simply false, not a crash
    QVERIFY(!manager->removeAccount(QStringLiteral("account-1")));
    QVERIFY(!manager->removeAccount(QStringLiteral("never-existed")));
}

void AccountsManagerTest::testRemovalSignalOrdering()
{
    Fixture f;
    auto *manager = f.makeManager();
    auto *second = manager->addAccount(QStringLiteral("Second"));
    second->setServer(QStringLiteral("second.example.org"));

    QStringList order;
    bool aliveWhenWarned = false;
    bool usableWhenWarned = false;
    bool goneWhenDone = false;

    connect(manager, &Imap::AccountsManager::accountAboutToBeRemoved, manager, [&](const QString &id) {
        order << QStringLiteral("about");
        auto *account = manager->accountById(id);
        // Still reachable, still owning its settings and its cache directory: this is
        // what MainWindow::forgetAccount() needs in order to unbind cleanly
        aliveWhenWarned = account != nullptr;
        usableWhenWarned = account && !account->cacheDirectory().isEmpty()
                && account->settings()->accountId() == id;
    });
    connect(manager, &Imap::AccountsManager::accountRemoved, manager, [&](const QString &id) {
        order << QStringLiteral("removed");
        goneWhenDone = manager->accountById(id) == nullptr;
    });

    QVERIFY(manager->removeAccount(QStringLiteral("account-1")));

    QCOMPARE(order, QStringList({QStringLiteral("about"), QStringLiteral("removed")}));
    QVERIFY(aliveWhenWarned);
    QVERIFY(usableWhenWarned);
    QVERIFY(goneWhenDone);
}

void AccountsManagerTest::testRemoveLastAccount()
{
    Fixture f;
    auto *manager = f.makeManager();
    auto *only = manager->accountAt(0);
    only->setServer(QStringLiteral("old.example.org"));
    const QString id = only->settings()->accountId();
    const QString cacheDir = only->cacheDirectory();
    QVERIFY(QDir().mkpath(cacheDir));

    QSignalSpy removed(manager, &Imap::AccountsManager::accountRemoved);
    QVERIFY(manager->removeAccount(id));

    // No account at all is a legitimate state; nothing is invented to fill the gap
    QCOMPARE(manager->accountCount(), 0);
    QCOMPARE(manager->accountIds(), QStringList());
    QVERIFY(!manager->accountAt(0));
    QVERIFY(!manager->accountById(id));
    QCOMPARE(removed.size(), 1);

    // ...and it really is gone from disk, not merely unlisted
    QCOMPARE(f.settings.value(SettingsNames::accountsList).toStringList(), QStringList());
    QVERIFY(!f.settings.contains(QStringLiteral("accounts/") + id + QLatin1Char('/')
                                 + SettingsNames::imapHostKey));
    QVERIFY(!QFileInfo::exists(cacheDir));

    // Adding one afterwards works, and does not reuse the id just released
    auto *fresh = manager->addAccount(QStringLiteral("Fresh"));
    QCOMPARE(manager->accountCount(), 1);
    QVERIFY(fresh->settings()->accountId() != id);
    QVERIFY(fresh->server().isEmpty());
}

void AccountsManagerTest::testDisplayName()
{
    Fixture f;
    auto *manager = f.makeManager();
    const QString id = SettingsNames::firstAccountId;

    // Never configured and never named: the id is all there is to show
    QCOMPARE(manager->displayName(id), id);

    // Still unnamed, but now recognisable from what it connects to
    manager->accountAt(0)->setServer(QStringLiteral("imap.example.org"));
    QCOMPARE(manager->displayName(id), QStringLiteral("imap.example.org"));
    manager->accountAt(0)->setUsername(QStringLiteral("jdoe"));
    QCOMPARE(manager->displayName(id), QStringLiteral("jdoe@imap.example.org"));

    QSignalSpy renamed(manager, &Imap::AccountsManager::displayNameChanged);
    manager->setDisplayName(id, QStringLiteral("Work"));
    QCOMPARE(renamed.size(), 1);
    QCOMPARE(manager->displayName(id), QStringLiteral("Work"));
    // ...and it is the name which persists, not the derived fallback
    QCOMPARE(f.settings.value(QStringLiteral("accounts/") + id + QLatin1Char('/')
                              + SettingsNames::accountDisplayName).toString(),
             QStringLiteral("Work"));

    QCOMPARE(manager->displayName(QStringLiteral("never-existed")), QString());
}

int main(int argc, char **argv)
{
    // Before anything can ask for a cache location: the accounts create directories
    // there, and those must not land in the developer's real cache.
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication app(argc, argv);
    AccountsManagerTest test;
    return QTest::qExec(&test, argc, argv);
}
