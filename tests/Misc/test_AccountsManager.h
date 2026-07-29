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

#ifndef TEST_ACCOUNTSMANAGER
#define TEST_ACCOUNTSMANAGER

#include <QtCore/QObject>

/** @short Tests for Imap::AccountsManager, the set of configured accounts */
class AccountsManagerTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    /** @short A configuration with no registry yet ends up with exactly one account */
    void testAdoptsPreRegistryConfiguration();
    /** @short A named profile keeps its own id rather than the default one */
    void testAdoptsProfileConfiguration();
    /** @short Accounts and their settings survive a restart */
    void testReloadsRegisteredAccounts();
    /** @short Added accounts get fresh ids and keep their settings apart */
    void testAddAccountKeepsSettingsSeparate();
    /** @short A new account starts blank, inheriting nothing from the existing ones */
    void testAddedAccountStartsUnconfigured();
    /** @short An id is never handed out twice, even after its account is removed */
    void testAccountIdsAreNeverReused();
    /** @short Removing drops the settings and the cache directory */
    void testRemoveAccount();
    /** @short accountAboutToBeRemoved fires while the account is still whole

    MainWindow::forgetAccount() relies on this: it is the only moment at which the
    window can let go of the models the account owns.
    */
    void testRemovalSignalOrdering();
    /** @short Removing the only account is allowed and leaves none

    The window runs empty until one is added, rather than the manager pretending an
    account still exists.
    */
    void testRemoveLastAccount();
    /** @short A name can be set and read back; unnamed accounts still show something */
    void testDisplayName();
};

#endif
