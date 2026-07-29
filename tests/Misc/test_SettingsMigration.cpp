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
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include "test_SettingsMigration.h"
#include "Common/AccountSettings.h"
#include "Common/SettingsNames.h"
#include "Composer/SenderIdentitiesModel.h"
#include "Imap/Model/Utils.h"

using Common::SettingsNames;

namespace {

/** @short A throwaway ini file, so nothing here can touch the developer's real config */
class ScopedSettings
{
public:
    ScopedSettings()
        : m_settings(m_dir.filePath(QStringLiteral("trojita.ini")), QSettings::IniFormat) {}
    QSettings *operator->() { return &m_settings; }
    QSettings *get() { return &m_settings; }
private:
    QTemporaryDir m_dir;
    QSettings m_settings;
};

QString migrated(const QString &key)
{
    return Common::AccountSettings::groupFor(SettingsNames::firstAccountId) + QLatin1Char('/') + key;
}

}

void SettingsMigrationTest::testMovesPerAccountKeysOnly()
{
    ScopedSettings s;
    s->setValue(SettingsNames::imapHostKey, QStringLiteral("imap.example.org"));
    s->setValue(SettingsNames::imapUserKey, QStringLiteral("jdoe"));
    s->setValue(SettingsNames::smtpHostKey, QStringLiteral("smtp.example.org"));
    s->setValue(SettingsNames::guiExpandedMailboxes, QStringList({QStringLiteral("INBOX")}));
    // ...and some which belong to the application as a whole
    s->setValue(SettingsNames::guiShowSystray, true);
    s->setValue(SettingsNames::addressbookPlugin, QStringLiteral("abook"));

    Imap::migrateSettingsToAccountGroups(s.get(), SettingsNames::firstAccountId);

    // Moved, with the value intact
    QCOMPARE(s->value(migrated(SettingsNames::imapHostKey)).toString(), QStringLiteral("imap.example.org"));
    QCOMPARE(s->value(migrated(SettingsNames::imapUserKey)).toString(), QStringLiteral("jdoe"));
    QCOMPARE(s->value(migrated(SettingsNames::smtpHostKey)).toString(), QStringLiteral("smtp.example.org"));
    QCOMPARE(s->value(migrated(SettingsNames::guiExpandedMailboxes)).toStringList(),
             QStringList({QStringLiteral("INBOX")}));

    // ...and gone from the top level, so nothing reads them by accident
    QVERIFY(!s->contains(SettingsNames::imapHostKey));
    QVERIFY(!s->contains(SettingsNames::imapUserKey));
    QVERIFY(!s->contains(SettingsNames::smtpHostKey));
    QVERIFY(!s->contains(SettingsNames::guiExpandedMailboxes));

    // Application-wide settings stayed exactly where they were
    QCOMPARE(s->value(SettingsNames::guiShowSystray).toBool(), true);
    QCOMPARE(s->value(SettingsNames::addressbookPlugin).toString(), QStringLiteral("abook"));
    QVERIFY(!s->contains(migrated(SettingsNames::guiShowSystray)));

}

void SettingsMigrationTest::testIdempotent()
{
    ScopedSettings s;
    s->setValue(SettingsNames::imapHostKey, QStringLiteral("imap.example.org"));
    s->setValue(SettingsNames::imapPortKey, 993);

    Imap::migrateSettingsToAccountGroups(s.get(), SettingsNames::firstAccountId);
    const auto afterFirst = s->allKeys();

    // migrateSettings() is called by both MainWindow and ImapAccess, so this really
    // does happen twice on every single start
    Imap::migrateSettingsToAccountGroups(s.get(), SettingsNames::firstAccountId);
    Imap::migrateSettingsToAccountGroups(s.get(), SettingsNames::firstAccountId);

    QCOMPARE(s->allKeys(), afterFirst);
    QCOMPARE(s->value(migrated(SettingsNames::imapHostKey)).toString(), QStringLiteral("imap.example.org"));
    QCOMPARE(s->value(migrated(SettingsNames::imapPortKey)).toInt(), 993);
}

void SettingsMigrationTest::testDoesNotClobberMigratedValues()
{
    ScopedSettings s;
    // What a half-finished migration from an earlier run looks like: the new value is
    // already in place while a stale copy still sits at the top level.
    s->setValue(migrated(SettingsNames::imapHostKey), QStringLiteral("new.example.org"));
    s->setValue(SettingsNames::imapHostKey, QStringLiteral("stale.example.org"));

    Imap::migrateSettingsToAccountGroups(s.get(), SettingsNames::firstAccountId);

    QCOMPARE(s->value(migrated(SettingsNames::imapHostKey)).toString(), QStringLiteral("new.example.org"));
    QVERIFY(!s->contains(SettingsNames::imapHostKey));
}

void SettingsMigrationTest::testEmptySettings()
{
    ScopedSettings s;
    QTemporaryDir cache;
    Imap::migrateAccountLayout(s.get(), SettingsNames::firstAccountId, cache.path(), cache.filePath(QStringLiteral("account-0")));

    QCOMPARE(s->value(SettingsNames::accountsSchemaVersion).toInt(),
             SettingsNames::accountsSchemaCurrent);
    // Nothing beyond the layout bookkeeping was invented along the way: the version,
    // and the registry naming the one account a fresh profile starts with
    auto keys = s->allKeys();
    keys.sort();
    QCOMPARE(keys, QStringList({SettingsNames::accountsList, SettingsNames::accountsNextId,
                                SettingsNames::accountsSchemaVersion}));
    QCOMPARE(s->value(SettingsNames::accountsList).toStringList(),
             QStringList({SettingsNames::firstAccountId}));
    // Seeded past account-0, so removing it and adding another cannot reuse that id
    QCOMPARE(s->value(SettingsNames::accountsNextId).toInt(), 1);
}

void SettingsMigrationTest::testPreservesValueTypes()
{
    ScopedSettings s;
    s->setValue(SettingsNames::imapPortKey, 143);
    s->setValue(SettingsNames::imapStartTlsKey, true);
    s->setValue(SettingsNames::imapNeedsNetwork, false);
    s->setValue(SettingsNames::imapBlacklistedCapabilities,
                QStringList({QStringLiteral("IDLE"), QStringLiteral("QRESYNC")}));

    Imap::migrateSettingsToAccountGroups(s.get(), SettingsNames::firstAccountId);

    QCOMPARE(s->value(migrated(SettingsNames::imapPortKey)).toInt(), 143);
    QCOMPARE(s->value(migrated(SettingsNames::imapStartTlsKey)).toBool(), true);
    QCOMPARE(s->value(migrated(SettingsNames::imapNeedsNetwork)).toBool(), false);
    QCOMPARE(s->value(migrated(SettingsNames::imapBlacklistedCapabilities)).toStringList(),
             QStringList({QStringLiteral("IDLE"), QStringLiteral("QRESYNC")}));
}

void SettingsMigrationTest::testMovesClearTextPasswords()
{
    ScopedSettings s;
    // Written by the ClearTextPassword plugin, which cannot link against Common
    // and therefore spells the same layout out by hand
    s->setValue(QStringLiteral("imap.auth.pass"), QStringLiteral("hunter2"));
    s->setValue(QStringLiteral("msa.smtp.auth.pass"), QStringLiteral("hunter3"));

    Imap::migrateSettingsToAccountGroups(s.get(), SettingsNames::firstAccountId);

    QCOMPARE(s->value(migrated(QStringLiteral("imap.auth.pass"))).toString(), QStringLiteral("hunter2"));
    QCOMPARE(s->value(migrated(QStringLiteral("msa.smtp.auth.pass"))).toString(), QStringLiteral("hunter3"));
    QVERIFY(!s->contains(QStringLiteral("imap.auth.pass")));
    QVERIFY(!s->contains(QStringLiteral("msa.smtp.auth.pass")));
}

void SettingsMigrationTest::testRunsAfterObsoleteKeyConversion()
{
    ScopedSettings s;
    // "imap.offline" is an obsolete key which migrateSettings() turns into
    // imap.startmode. That conversion speaks the flat layout, so it has to happen
    // before anything is moved -- otherwise its output would be left behind.
    s->setValue(SettingsNames::obsImapStartOffline, true);

    Imap::migrateSettings(s.get());

    QVERIFY(!s->contains(SettingsNames::obsImapStartOffline));
    // migrateSettings() only converts obsolete keys; the move is the ladder's job
    QCOMPARE(s->value(SettingsNames::imapStartMode).toString(), SettingsNames::netOffline);

    QTemporaryDir cache;
    Imap::migrateAccountLayout(s.get(), SettingsNames::firstAccountId, cache.path(), cache.filePath(QStringLiteral("account-0")));
    QCOMPARE(s->value(migrated(SettingsNames::imapStartMode)).toString(), SettingsNames::netOffline);
    QVERIFY(!s->contains(SettingsNames::imapStartMode));
}

void SettingsMigrationTest::testProfileKeepsItsOwnAccountId()
{
    ScopedSettings s;
    // "trojita -p work" keeps its own settings file, and inside it ImapAccess uses
    // the profile name as the account id -- so that is where the migration has to
    // put things. Targeting the default id instead would bring the account back up
    // completely unconfigured.
    const QString profile = QStringLiteral("work");
    s->setValue(SettingsNames::imapHostKey, QStringLiteral("imap.example.org"));
    s->setValue(QStringLiteral("imap.auth.pass"), QStringLiteral("hunter2"));

    Imap::migrateSettingsToAccountGroups(s.get(), profile);

    const QString prefix = Common::AccountSettings::groupFor(profile) + QLatin1Char('/');
    QCOMPARE(s->value(prefix + SettingsNames::imapHostKey).toString(), QStringLiteral("imap.example.org"));
    QCOMPARE(s->value(prefix + QLatin1String("imap.auth.pass")).toString(), QStringLiteral("hunter2"));
    // ...and nothing landed under the default account
    QVERIFY(!s->contains(migrated(SettingsNames::imapHostKey)));
    QVERIFY(!s->contains(SettingsNames::imapHostKey));
}

void SettingsMigrationTest::testMovesIdentities()
{
    ScopedSettings s;
    QTemporaryDir cache;
    // A QSettings array, i.e. a set of keys under one prefix rather than a single key
    s->beginWriteArray(SettingsNames::identitiesKey);
    s->setArrayIndex(0);
    s->setValue(SettingsNames::realNameKey, QStringLiteral("J. Doe"));
    s->setValue(SettingsNames::addressKey, QStringLiteral("jdoe@example.org"));
    s->setArrayIndex(1);
    s->setValue(SettingsNames::realNameKey, QStringLiteral("J. Doe (work)"));
    s->setValue(SettingsNames::addressKey, QStringLiteral("j.doe@work.example.org"));
    s->endArray();

    Imap::migrateAccountLayout(s.get(), SettingsNames::firstAccountId, cache.path(),
                               cache.filePath(QStringLiteral("account-0")));

    // Both entries, and the array's size marker, ended up under the account
    const QString prefix = Common::AccountSettings::groupFor(SettingsNames::firstAccountId)
            + QLatin1Char('/');
    QCOMPARE(s->value(prefix + SettingsNames::identitiesKey + QLatin1String("/size")).toInt(), 2);
    QCOMPARE(s->value(prefix + SettingsNames::identitiesKey + QLatin1String("/1/")
                      + SettingsNames::addressKey).toString(),
             QStringLiteral("jdoe@example.org"));
    QCOMPARE(s->value(prefix + SettingsNames::identitiesKey + QLatin1String("/2/")
                      + SettingsNames::realNameKey).toString(),
             QStringLiteral("J. Doe (work)"));

    // ...and nothing identity-shaped is left at the top level
    for (const auto &key : s->allKeys()) {
        QVERIFY2(!key.startsWith(SettingsNames::identitiesKey + QLatin1Char('/')),
                 qPrintable(key));
    }

    // Read back through the model which owns the format
    Composer::SenderIdentitiesModel identities;
    identities.loadFromSettings(*s.get(), prefix);
    QCOMPARE(identities.rowCount(), 2);
}

void SettingsMigrationTest::testLadderVersioning()
{
    ScopedSettings s;
    QTemporaryDir cacheRoot;
    const QString legacy = cacheRoot.path() + QLatin1Char('/');
    const QString account = legacy + QLatin1String("account-0/");

    s->setValue(SettingsNames::imapHostKey, QStringLiteral("imap.example.org"));

    Imap::migrateAccountLayout(s.get(), SettingsNames::firstAccountId, legacy, account);
    QCOMPARE(s->value(SettingsNames::accountsSchemaVersion).toInt(),
             SettingsNames::accountsSchemaCurrent);
    QCOMPARE(s->value(migrated(SettingsNames::imapHostKey)).toString(), QStringLiteral("imap.example.org"));

    // A rung already climbed is not climbed again: put a flat key back and check the
    // ladder leaves it alone now that it has recorded being past that step.
    s->setValue(SettingsNames::imapHostKey, QStringLiteral("stale.example.org"));
    Imap::migrateAccountLayout(s.get(), SettingsNames::firstAccountId, legacy, account);
    QCOMPARE(s->value(SettingsNames::imapHostKey).toString(), QStringLiteral("stale.example.org"));
    QCOMPARE(s->value(migrated(SettingsNames::imapHostKey)).toString(), QStringLiteral("imap.example.org"));
}

void SettingsMigrationTest::testRefusesDowngrade()
{
    ScopedSettings s;
    QTemporaryDir cacheRoot;
    // Written by some future Trojita which knows a layout this build does not
    s->setValue(SettingsNames::accountsSchemaVersion, SettingsNames::accountsSchemaCurrent + 5);
    s->setValue(migrated(SettingsNames::imapHostKey), QStringLiteral("imap.example.org"));

    Imap::migrateAccountLayout(s.get(), SettingsNames::firstAccountId, cacheRoot.path(),
                               cacheRoot.filePath(QStringLiteral("account-0")));

    // Left strictly alone -- neither downgraded nor damaged
    QCOMPARE(s->value(SettingsNames::accountsSchemaVersion).toInt(),
             SettingsNames::accountsSchemaCurrent + 5);
    QCOMPARE(s->value(migrated(SettingsNames::imapHostKey)).toString(), QStringLiteral("imap.example.org"));
}

namespace {

void touch(const QString &path, const QByteArray &contents)
{
    QFile f(path);
    QVERIFY2(f.open(QIODevice::WriteOnly), qPrintable(path));
    f.write(contents);
}

/** @short The name DiskPartCache would give the per-mailbox directory of @p mailbox */
QString partDirName(const QString &mailbox)
{
    return QString::fromUtf8(mailbox.toUtf8().toBase64());
}

}

void SettingsMigrationTest::testCacheMigration()
{
    QTemporaryDir root;
    const QString legacy = root.path() + QLatin1Char('/');
    const QString account = legacy + QLatin1String("account-0/");

    touch(legacy + QLatin1String("imap.cache.sqlite"), QByteArrayLiteral("sqlite"));
    touch(legacy + QLatin1String("imap.cache.sqlite-wal"), QByteArrayLiteral("wal"));
    const QString inbox = partDirName(QStringLiteral("INBOX"));
    const QString sent = partDirName(QStringLiteral("Sent Items"));
    QVERIFY(QDir().mkpath(legacy + inbox));
    QVERIFY(QDir().mkpath(legacy + sent));
    touch(legacy + inbox + QLatin1String("/part"), QByteArrayLiteral("body"));

    QVERIFY(Imap::migrateCacheToAccountDirectory(legacy, account));

    QVERIFY(QFileInfo::exists(account + QLatin1String("imap.cache.sqlite")));
    // The SQLite sidecars have to travel with the database or it is left inconsistent
    QVERIFY(QFileInfo::exists(account + QLatin1String("imap.cache.sqlite-wal")));
    QVERIFY(QFileInfo::exists(account + inbox + QLatin1String("/part")));
    QVERIFY(QFileInfo::exists(account + sent));

    QVERIFY(!QFileInfo::exists(legacy + QLatin1String("imap.cache.sqlite")));
    QVERIFY(!QFileInfo::exists(legacy + inbox));
    QVERIFY(!QFileInfo::exists(legacy + sent));
}

void SettingsMigrationTest::testCacheMigrationLeavesNonCacheAlone()
{
    QTemporaryDir root;
    const QString legacy = root.path() + QLatin1Char('/');
    const QString account = legacy + QLatin1String("account-0/");

    touch(legacy + QLatin1String("imap.cache.sqlite"), QByteArrayLiteral("sqlite"));
    // These share the cache root but are not this account's cache
    touch(legacy + QLatin1String("trojita-connection-log"), QByteArrayLiteral("log"));
    QVERIFY(QDir().mkpath(legacy + QLatin1String("Drafts")));
    touch(legacy + QLatin1String("Drafts/123.draft"), QByteArrayLiteral("draft"));

    QVERIFY(Imap::migrateCacheToAccountDirectory(legacy, account));

    QVERIFY(QFileInfo::exists(account + QLatin1String("imap.cache.sqlite")));
    QVERIFY(QFileInfo::exists(legacy + QLatin1String("trojita-connection-log")));
    QVERIFY(QFileInfo::exists(legacy + QLatin1String("Drafts/123.draft")));
    QVERIFY(!QFileInfo::exists(account + QLatin1String("Drafts")));
}

void SettingsMigrationTest::testCacheMigrationNoOps()
{
    QTemporaryDir root;
    const QString legacy = root.path() + QLatin1Char('/');

    // Same directory: a profile already had its own, nothing to do
    QVERIFY(Imap::migrateCacheToAccountDirectory(legacy, legacy));

    // Nothing which looks like a cache, so the account directory is not even created
    touch(legacy + QLatin1String("trojita-connection-log"), QByteArrayLiteral("log"));
    const QString account = legacy + QLatin1String("account-0/");
    QVERIFY(Imap::migrateCacheToAccountDirectory(legacy, account));
    QVERIFY(!QFileInfo::exists(account));

    // A legacy directory which does not exist at all
    QVERIFY(Imap::migrateCacheToAccountDirectory(legacy + QLatin1String("nope/"), account));
}

QTEST_GUILESS_MAIN(SettingsMigrationTest)
