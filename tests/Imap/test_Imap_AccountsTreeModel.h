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

#ifndef TEST_IMAP_ACCOUNTSTREEMODEL
#define TEST_IMAP_ACCOUNTSTREEMODEL

#include <QtCore/QObject>

/** @short Unit tests for Imap::Mailbox::AccountsTreeModel

This is the Phase 0 gate of the multi-account plan (docs/multiaccount.md): the
composite mailbox tree has to stay consistent while several source models insert,
remove and reorder rows underneath live persistent indexes. Everything here runs
against QAbstractItemModelTester so that any structural violation is reported at
the point it happens rather than as a later crash.
*/
class AccountsTreeModelTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    /** @short The composite exposes one root row per account, mailboxes below */
    void testBasicStructure();
    /** @short mapToSource()/mapFromSource() round-trip for every item */
    void testMapping();
    /** @short Two accounts owning identically named mailboxes stay distinct */
    void testIdenticalMailboxNames();
    /** @short Rows arriving asynchronously below an already-populated account */
    void testAsyncInsertion();
    /** @short Removing rows invalidates exactly the affected persistent indexes */
    void testRemoval();
    /** @short Persistent indexes survive a source sort (layoutChanged) */
    void testLayoutChangePreservesPersistentIndexes();
    /** @short Reordering rows via a real move */
    void testRowMove();
    /** @short A source reset does not leave stale nodes behind */
    void testSourceReset();
    /** @short Adding and removing whole accounts at runtime */
    void testAddRemoveAccounts();
    /** @short Account roots are not drop targets, mailboxes still are */
    void testAccountRootIsNotDroppable();
    /** @short A source model being destroyed takes its branch with it

    This is what happens when an account is removed: AccountsManager deletes the
    ImapAccess, which deletes every model it owns, while the composite is still
    showing that account's mailboxes.
    */
    void testSourceModelDestroyed();
    /** @short ...and the surviving accounts are still usable afterwards */
    void testSurvivesDestroyedSourceWithLiveSelection();
    /** @short Imap::deproxifiedIndex() walks through the composite too */
    void testDeproxifiedIndexTraversesComposite();
    /** @short MailboxFinder searches below one account, not across all of them */
    void testMailboxFinderRespectsSearchRoot();
};

#endif
