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
#ifndef IMAP_MAILBOX_UTILS_H
#define IMAP_MAILBOX_UTILS_H

#include <QDateTime>
#include <QModelIndex>
#include <QObject>

class QSettings;
class QSslCertificate;
class QSslError;

namespace Imap {
namespace Mailbox {

/** @short Return the name of a log file for logging IMAP communication */
QString persistentLogFileName();

/** @short Return a system/platform version */
QString systemPlatformVersion();

}

QString formatDateTimeWithTimeZoneAtEnd(const QDateTime &now, const QString &format);
QString dateTimeToRfc2822(const QDateTime &now);
QString dateTimeToInternalDate(const QDateTime &now);

void migrateSettings(QSettings *settings);

/** @short Move the single configured account's keys below "accounts/<accountId>/"

@p accountId must be the very id that account will use afterwards -- for a named
profile that is the profile name, not SettingsNames::firstAccountId, or the account
would come back up unconfigured.

Idempotent on its own; one rung of the migrateAccountLayout() ladder.
*/
void migrateSettingsToAccountGroups(QSettings *settings, const QString &accountId);

/** @short Bring the on-disk layout of one account up to accountsSchemaCurrent

A version ladder counted by SettingsNames::accountsSchemaVersion, in the same shape
as the one SQLCache::open() runs for the cache database: each step upgrades from one
version to the next and records that it did, so an interrupted run resumes where it
stopped instead of starting over.

@p legacyCacheDir and @p accountCacheDir may be equal, in which case the cache step
has nothing to do. Never fatal: a failed step is reported and the ladder still
records progress, because everything it touches is regenerable.
*/
void migrateAccountLayout(QSettings *settings, const QString &accountId,
                          const QString &legacyCacheDir, const QString &accountCacheDir);

/** @short Move a pre-multi-account on-disk cache into the account's own directory

Before multi-account support the single account's cache lived directly in the cache
root, which is shared with things that are *not* an account's cache -- the connection
log and the autosaved drafts. Only what can be positively identified as cache is
moved: the SQL cache file and the base64-named per-mailbox part directories.

Returns false if anything could not be moved. A cache is regenerable, so callers are
expected to carry on regardless rather than treat that as fatal.
*/
bool migrateCacheToAccountDirectory(const QString &legacyDir, const QString &accountDir);

QModelIndex deproxifiedIndex(const QModelIndex& index);

/** @short The account id of the Imap::Mailbox::Model which ultimately owns @p index

Returns an empty string if the index does not resolve to a Model, or if that Model
was never associated with an account. See Imap::Mailbox::Model::accountId().
*/
QString accountIdOfIndex(const QModelIndex &index);

bool removeRecursively(const QString &dirName);

}


#endif // IMAP_MAILBOX_UTILS_H
