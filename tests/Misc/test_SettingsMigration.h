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

#ifndef TEST_SETTINGSMIGRATION
#define TEST_SETTINGSMIGRATION

#include <QtCore/QObject>

/** @short Tests for the move of per-account settings below "accounts/<id>/"

Losing or mangling these is losing the user's account configuration, so the
migration gets its own coverage rather than being exercised only indirectly.
*/
class SettingsMigrationTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    /** @short Account-owned keys move; application-wide keys stay put */
    void testMovesPerAccountKeysOnly();
    /** @short Running it twice must not undo or duplicate anything */
    void testIdempotent();
    /** @short An already-migrated value wins over a leftover flat one */
    void testDoesNotClobberMigratedValues();
    /** @short A fresh profile with no settings at all is simply marked as current */
    void testEmptySettings();
    /** @short Values survive verbatim, including the non-string ones */
    void testPreservesValueTypes();
    /** @short The cleartext password plugin's keys travel with the account */
    void testMovesClearTextPasswords();
    /** @short The obsolete-key conversions still run before anything is moved */
    void testRunsAfterObsoleteKeyConversion();

    /** @short A named profile migrates to *its* id, not to the default one */
    void testProfileKeepsItsOwnAccountId();
    /** @short Identities move into the account which sends through them */
    void testMovesIdentities();
    /** @short The ladder records how far it got, and skips rungs already done */
    void testLadderVersioning();
    /** @short Settings written by a newer Trojita are left strictly alone */
    void testRefusesDowngrade();
    /** @short The SQL cache and the per-mailbox part directories move... */
    void testCacheMigration();
    /** @short ...while the connection log and the drafts, which are not cache, do not */
    void testCacheMigrationLeavesNonCacheAlone();
    /** @short Nothing to move, or nowhere to move it to */
    void testCacheMigrationNoOps();
};

#endif
