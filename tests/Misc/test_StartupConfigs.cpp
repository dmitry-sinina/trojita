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
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "test_StartupConfigs.h"
#include "Common/AccountSettings.h"
#include "Common/SettingsNames.h"
#include "Imap/Model/AccountsManager.h"
#include "Imap/Model/ImapAccess.h"
#include "Plugins/PluginManager.h"

using Common::SettingsNames;

namespace {

/** @short A manager over a config file written out by hand, as on a real start */
class Fixture
{
public:
    explicit Fixture(const QString &iniBody)
        : path(dir.filePath(QStringLiteral("trojita.ini")))
    {
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(iniBody.toUtf8());
        f.close();
        settings.reset(new QSettings(path, QSettings::IniFormat));
        plugins.reset(new Plugins::PluginManager(nullptr, settings.get(),
                                                 QStringLiteral("plugin/addressbook"),
                                                 QStringLiteral("plugin/password"),
                                                 QStringLiteral("plugin/spellchecker")));
    }

    Imap::AccountsManager *makeManager()
    {
        managers.emplace_back(new Imap::AccountsManager(nullptr, settings.get(), plugins.get(), QString()));
        return managers.back().get();
    }

    QTemporaryDir dir;
    QString path;
    std::unique_ptr<QSettings> settings;
    std::unique_ptr<Plugins::PluginManager> plugins;
    std::vector<std::unique_ptr<Imap::AccountsManager>> managers;
};

}

void StartupConfigsTest::testNoAccounts()
{
    // Exactly what deleting the last account leaves behind
    Fixture f(QStringLiteral("[General]\naccounts.list=\naccounts.schemaVersion=4\naccounts.nextId=3\n"));
    auto *manager = f.makeManager();

    // An empty "accounts.list=" reads back as a list holding one empty string; taking
    // that at face value built a nameless account, which normalised to account-0 and
    // silently resurrected the one just deleted
    QCOMPARE(manager->accountCount(), 0);
    QCOMPARE(manager->accountIds(), QStringList());
    QVERIFY(!manager->accountAt(0));
}

void StartupConfigsTest::testNoAccountsSurvivesRestart()
{
    Fixture f(QStringLiteral("[General]\naccounts.list=\naccounts.schemaVersion=4\naccounts.nextId=3\n"));
    QCOMPARE(f.makeManager()->accountCount(), 0);
    // A second manager over the same settings, i.e. the next start
    QCOMPARE(f.makeManager()->accountCount(), 0);
    QCOMPARE(f.settings->value(SettingsNames::accountsList).toStringList().join(QLatin1Char(',')),
             QString());
}

void StartupConfigsTest::testRegisteredButUnconfigured()
{
    // Registered, but its settings group was never written
    Fixture f(QStringLiteral("[General]\naccounts.list=account-9\naccounts.schemaVersion=4\naccounts.nextId=10\n"));
    auto *manager = f.makeManager();

    QCOMPARE(manager->accountCount(), 1);
    QCOMPARE(manager->accountIds(), QStringList({QStringLiteral("account-9")}));
    QVERIFY(!manager->accountAt(0)->isConfigured());
}

void StartupConfigsTest::testPreRegistryConfigIsAdopted()
{
    // No schema version at all: the flat, pre-multi-account layout
    Fixture f(QStringLiteral("[General]\nimap.method=SSL\nimap.host=old.example.org\n"));
    auto *manager = f.makeManager();

    QCOMPARE(manager->accountCount(), 1);
    QCOMPARE(manager->accountIds(), QStringList({SettingsNames::firstAccountId}));
    QCOMPARE(manager->accountAt(0)->server(), QStringLiteral("old.example.org"));
    // ...and the migration recorded it, so the next start takes the registry path
    QCOMPARE(f.settings->value(SettingsNames::accountsSchemaVersion).toInt(),
             SettingsNames::accountsSchemaCurrent);
}

int main(int argc, char **argv)
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication app(argc, argv);
    StartupConfigsTest test;
    return QTest::qExec(&test, argc, argv);
}
