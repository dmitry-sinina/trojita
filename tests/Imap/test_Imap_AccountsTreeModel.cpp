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

#include <QAbstractItemModelTester>
#include <QItemSelectionModel>
#include <QSignalSpy>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QTest>
#include <QTimer>

#include "test_Imap_AccountsTreeModel.h"
#include "Imap/Model/AccountsTreeModel.h"
#include "Imap/Model/ItemRoles.h"
#include "Imap/Model/MailboxFinder.h"
#include "Imap/Model/Utils.h"

using namespace Imap::Mailbox;

namespace {

/** @short Build a mailbox-like tree: INBOX with children, plus the extra top-level names */
QStandardItem *makeMailboxItem(const QString &name)
{
    auto *item = new QStandardItem(name);
    // What MailboxFinder actually navigates by
    item->setData(name, Imap::Mailbox::RoleMailboxName);
    item->setData(QStringLiteral("/"), Imap::Mailbox::RoleMailboxSeparator);
    return item;
}

QStandardItemModel *makeAccount(const QStringList &topLevel, const QStringList &belowInbox = QStringList())
{
    auto *model = new QStandardItemModel;
    for (const auto &name : topLevel) {
        auto *item = makeMailboxItem(name);
        if (name == QLatin1String("INBOX")) {
            for (const auto &child : belowInbox)
                item->appendRow(makeMailboxItem(QStringLiteral("INBOX/") + child));
        }
        model->appendRow(item);
    }
    return model;
}

QStringList childNames(const QAbstractItemModel *model, const QModelIndex &parent)
{
    QStringList res;
    for (int i = 0; i < model->rowCount(parent); ++i)
        res << model->index(i, 0, parent).data(Qt::DisplayRole).toString();
    return res;
}

/** @short A flat list which actually implements moveRows()

QStandardItemModel does not, so it cannot exercise the rowsMoved forwarding.
*/
class MovableListModel : public QAbstractListModel
{
    // No Q_OBJECT on purpose: it needs no signals or slots of its own, and this
    // keeps it out of AUTOMOC's way inside a .cpp
public:
    explicit MovableListModel(const QStringList &items, QObject *parent = nullptr)
        : QAbstractListModel(parent), m_items(items) {}

    int rowCount(const QModelIndex &parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : m_items.size();
    }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() >= m_items.size() || role != Qt::DisplayRole)
            return QVariant();
        return m_items.at(index.row());
    }

    bool moveRows(const QModelIndex &sourceParent, int sourceRow, int count,
                  const QModelIndex &destinationParent, int destinationChild) override
    {
        if (sourceParent.isValid() || destinationParent.isValid())
            return false;
        if (!beginMoveRows(sourceParent, sourceRow, sourceRow + count - 1, destinationParent, destinationChild))
            return false;
        const QStringList moved = m_items.mid(sourceRow, count);
        for (int i = 0; i < count; ++i)
            m_items.removeAt(sourceRow);
        const int insertAt = destinationChild > sourceRow ? destinationChild - count : destinationChild;
        for (int i = 0; i < count; ++i)
            m_items.insert(insertAt + i, moved.at(i));
        endMoveRows();
        return true;
    }

private:
    QStringList m_items;
};

}

void AccountsTreeModelTest::testBasicStructure()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    auto *work = makeAccount({QStringLiteral("INBOX"), QStringLiteral("Sent")},
                             {QStringLiteral("Projects"), QStringLiteral("Archive")});
    auto *home = makeAccount({QStringLiteral("INBOX")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);
    composite.addAccount(QStringLiteral("account-1"), QStringLiteral("Home"), home);

    QCOMPARE(composite.accountCount(), 2);
    QCOMPARE(composite.rowCount(), 2);
    QCOMPARE(childNames(&composite, QModelIndex()), QStringList({QStringLiteral("Work"), QStringLiteral("Home")}));

    const QModelIndex workRoot = composite.index(0, 0);
    QVERIFY(composite.isAccountNode(workRoot));
    QCOMPARE(workRoot.data(RoleAccountId).toString(), QStringLiteral("account-0"));
    QCOMPARE(workRoot.data(RoleIsAccountRoot).toBool(), true);
    QVERIFY(!composite.parent(workRoot).isValid());
    QCOMPARE(childNames(&composite, workRoot), QStringList({QStringLiteral("INBOX"), QStringLiteral("Sent")}));

    const QModelIndex workInbox = composite.index(0, 0, workRoot);
    QVERIFY(!composite.isAccountNode(workInbox));
    QCOMPARE(workInbox.data(RoleIsAccountRoot).toBool(), false);
    QCOMPARE(workInbox.data(RoleAccountId).toString(), QStringLiteral("account-0"));
    QCOMPARE(composite.parent(workInbox), workRoot);
    QCOMPARE(childNames(&composite, workInbox),
             QStringList({QStringLiteral("INBOX/Projects"), QStringLiteral("INBOX/Archive")}));

    // The nested child's parent chain has to climb all the way back to the account
    const QModelIndex projects = composite.index(0, 0, workInbox);
    QCOMPARE(composite.parent(projects), workInbox);
    QCOMPARE(composite.parent(composite.parent(projects)), workRoot);

    delete work;
    delete home;
}

void AccountsTreeModelTest::testMapping()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    auto *work = makeAccount({QStringLiteral("INBOX")}, {QStringLiteral("Projects")});
    auto *home = makeAccount({QStringLiteral("INBOX"), QStringLiteral("Trash")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);
    composite.addAccount(QStringLiteral("account-1"), QStringLiteral("Home"), home);

    // Account roots have no source counterpart
    QVERIFY(!composite.mapToSource(composite.index(0, 0)).isValid());
    QCOMPARE(composite.sourceModelFor(composite.index(0, 0)), work);
    QCOMPARE(composite.sourceModelFor(composite.index(1, 0)), home);

    const QModelIndex projects = composite.index(0, 0, composite.index(0, 0, composite.index(0, 0)));
    const QModelIndex source = composite.mapToSource(projects);
    QVERIFY(source.isValid());
    QCOMPARE(source.model(), work);
    QCOMPARE(source.data(Qt::DisplayRole).toString(), QStringLiteral("INBOX/Projects"));
    QCOMPARE(composite.mapFromSource(source), projects);

    // ...and the same index must not be reachable from the other account
    const QModelIndex homeTrash = composite.index(1, 0, composite.index(1, 0));
    QCOMPARE(composite.mapFromSource(composite.mapToSource(homeTrash)), homeTrash);
    QVERIFY(composite.mapFromSource(composite.mapToSource(homeTrash)) != projects);

    delete work;
    delete home;
}

void AccountsTreeModelTest::testIdenticalMailboxNames()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    // The exact scenario the plan calls out: same folder names must never collide
    auto *work = makeAccount({QStringLiteral("INBOX")}, {QStringLiteral("Archive")});
    auto *home = makeAccount({QStringLiteral("INBOX")}, {QStringLiteral("Archive")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);
    composite.addAccount(QStringLiteral("account-1"), QStringLiteral("Home"), home);

    const QModelIndex workArchive = composite.index(0, 0, composite.index(0, 0, composite.index(0, 0)));
    const QModelIndex homeArchive = composite.index(0, 0, composite.index(0, 0, composite.index(1, 0)));

    QCOMPARE(workArchive.data(Qt::DisplayRole).toString(), QStringLiteral("INBOX/Archive"));
    QCOMPARE(homeArchive.data(Qt::DisplayRole).toString(), QStringLiteral("INBOX/Archive"));
    QVERIFY(workArchive != homeArchive);
    QCOMPARE(workArchive.data(RoleAccountId).toString(), QStringLiteral("account-0"));
    QCOMPARE(homeArchive.data(RoleAccountId).toString(), QStringLiteral("account-1"));
    QCOMPARE(composite.accountIdFor(workArchive), QStringLiteral("account-0"));
    QCOMPARE(composite.accountIdFor(homeArchive), QStringLiteral("account-1"));
    QVERIFY(composite.mapToSource(workArchive) != composite.mapToSource(homeArchive));

    delete work;
    delete home;
}

void AccountsTreeModelTest::testAsyncInsertion()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    // This mirrors how the mailbox tree really fills up: the account is registered
    // while empty and the mailboxes arrive later, from the event loop, below an item
    // the user may already have expanded.
    auto *work = new QStandardItemModel;
    auto *home = makeAccount({QStringLiteral("INBOX")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);
    composite.addAccount(QStringLiteral("account-1"), QStringLiteral("Home"), home);

    QCOMPARE(composite.rowCount(composite.index(0, 0)), 0);

    QPersistentModelIndex workRoot(composite.index(0, 0));
    QPersistentModelIndex homeRoot(composite.index(1, 0));
    QPersistentModelIndex homeInbox(composite.index(0, 0, composite.index(1, 0)));

    QSignalSpy inserted(&composite, &QAbstractItemModel::rowsInserted);

    QTimer::singleShot(0, work, [work]() {
        auto *inbox = new QStandardItem(QStringLiteral("INBOX"));
        work->appendRow(inbox);
        inbox->appendRow(new QStandardItem(QStringLiteral("Projects")));
    });
    QTRY_COMPARE(composite.rowCount(composite.index(0, 0)), 1);

    QVERIFY(inserted.size() >= 1);
    // The insertion must be reported below the *account* item, not the invisible root
    QCOMPARE(inserted.first().at(0).value<QModelIndex>(), QModelIndex(workRoot));

    // Everything that existed before is still where it was
    QVERIFY(workRoot.isValid());
    QVERIFY(homeRoot.isValid());
    QVERIFY(homeInbox.isValid());
    QCOMPARE(homeInbox.data(Qt::DisplayRole).toString(), QStringLiteral("INBOX"));
    QCOMPARE(composite.accountIdFor(homeInbox), QStringLiteral("account-1"));

    const QModelIndex workInbox = composite.index(0, 0, composite.index(0, 0));
    QCOMPARE(workInbox.data(Qt::DisplayRole).toString(), QStringLiteral("INBOX"));
    QCOMPARE(composite.rowCount(workInbox), 1);
    QCOMPARE(composite.index(0, 0, workInbox).data(Qt::DisplayRole).toString(), QStringLiteral("Projects"));

    delete work;
    delete home;
}

void AccountsTreeModelTest::testRemoval()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    auto *work = makeAccount({QStringLiteral("INBOX"), QStringLiteral("Sent"), QStringLiteral("Trash")});
    auto *home = makeAccount({QStringLiteral("INBOX")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);
    composite.addAccount(QStringLiteral("account-1"), QStringLiteral("Home"), home);

    const QModelIndex workRoot = composite.index(0, 0);
    QPersistentModelIndex inbox(composite.index(0, 0, workRoot));
    QPersistentModelIndex sent(composite.index(1, 0, workRoot));
    QPersistentModelIndex trash(composite.index(2, 0, workRoot));
    QPersistentModelIndex otherAccount(composite.index(0, 0, composite.index(1, 0)));

    work->removeRow(1); // drop "Sent"

    QVERIFY(inbox.isValid());
    QVERIFY(!sent.isValid());
    QVERIFY(trash.isValid());
    // ...and the survivor shifted up by exactly one row
    QCOMPARE(trash.row(), 1);
    QCOMPARE(trash.data(Qt::DisplayRole).toString(), QStringLiteral("Trash"));
    // The untouched account is completely unaffected
    QVERIFY(otherAccount.isValid());
    QCOMPARE(otherAccount.data(Qt::DisplayRole).toString(), QStringLiteral("INBOX"));

    QCOMPARE(childNames(&composite, workRoot), QStringList({QStringLiteral("INBOX"), QStringLiteral("Trash")}));

    delete work;
    delete home;
}

void AccountsTreeModelTest::testLayoutChangePreservesPersistentIndexes()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    // A QSortFilterProxyModel in front of the account is what PrettyMailboxModel is,
    // and re-sorting it is the layoutChanged case the plan flags as the crash risk.
    auto *work = makeAccount({QStringLiteral("Sent"), QStringLiteral("INBOX"), QStringLiteral("Archive")});
    auto *sorted = new QSortFilterProxyModel;
    sorted->setSourceModel(work);
    auto *home = makeAccount({QStringLiteral("INBOX")});

    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), sorted);
    composite.addAccount(QStringLiteral("account-1"), QStringLiteral("Home"), home);

    const QModelIndex workRoot = composite.index(0, 0);
    QCOMPARE(childNames(&composite, workRoot),
             QStringList({QStringLiteral("Sent"), QStringLiteral("INBOX"), QStringLiteral("Archive")}));

    QPersistentModelIndex sent(composite.index(0, 0, workRoot));
    QPersistentModelIndex inbox(composite.index(1, 0, workRoot));
    QPersistentModelIndex archive(composite.index(2, 0, workRoot));
    QPersistentModelIndex homeInbox(composite.index(0, 0, composite.index(1, 0)));

    // A selection holds persistent indexes too -- exactly what a live view does
    QItemSelectionModel selection(&composite);
    selection.select(QModelIndex(inbox), QItemSelectionModel::Select);

    QSignalSpy layoutSpy(&composite, &QAbstractItemModel::layoutChanged);
    sorted->sort(0, Qt::AscendingOrder);
    QCOMPARE(layoutSpy.size(), 1);

    QCOMPARE(childNames(&composite, workRoot),
             QStringList({QStringLiteral("Archive"), QStringLiteral("INBOX"), QStringLiteral("Sent")}));

    // Every persistent index must now point at the same *item*, at its new row
    QVERIFY(archive.isValid());
    QVERIFY(inbox.isValid());
    QVERIFY(sent.isValid());
    QCOMPARE(archive.row(), 0);
    QCOMPARE(inbox.row(), 1);
    QCOMPARE(sent.row(), 2);
    QCOMPARE(archive.data(Qt::DisplayRole).toString(), QStringLiteral("Archive"));
    QCOMPARE(inbox.data(Qt::DisplayRole).toString(), QStringLiteral("INBOX"));
    QCOMPARE(sent.data(Qt::DisplayRole).toString(), QStringLiteral("Sent"));

    // The selection followed the item rather than the row number
    QCOMPARE(selection.selectedIndexes().size(), 1);
    QCOMPARE(selection.selectedIndexes().first().data(Qt::DisplayRole).toString(), QStringLiteral("INBOX"));

    // The other account was not disturbed
    QVERIFY(homeInbox.isValid());
    QCOMPARE(homeInbox.row(), 0);

    delete sorted;
    delete work;
    delete home;
}

void AccountsTreeModelTest::testRowMove()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    auto *work = new MovableListModel({QStringLiteral("INBOX"), QStringLiteral("Sent"), QStringLiteral("Trash")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);

    const QModelIndex workRoot = composite.index(0, 0);
    QPersistentModelIndex trash(composite.index(2, 0, workRoot));

    QVERIFY(work->moveRows(QModelIndex(), 2, 1, QModelIndex(), 0));

    QCOMPARE(childNames(&composite, workRoot),
             QStringList({QStringLiteral("Trash"), QStringLiteral("INBOX"), QStringLiteral("Sent")}));
    QVERIFY(trash.isValid());
    QCOMPARE(trash.row(), 0);
    QCOMPARE(trash.data(Qt::DisplayRole).toString(), QStringLiteral("Trash"));

    delete work;
}

void AccountsTreeModelTest::testSourceReset()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    auto *work = makeAccount({QStringLiteral("INBOX"), QStringLiteral("Sent")});
    auto *home = makeAccount({QStringLiteral("INBOX")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);
    composite.addAccount(QStringLiteral("account-1"), QStringLiteral("Home"), home);

    QPersistentModelIndex sent(composite.index(1, 0, composite.index(0, 0)));
    QVERIFY(sent.isValid());

    // What happens on a reconnect: the account throws its mailbox list away and
    // rebuilds it. Stale nodes pointing at the old items must not survive.
    work->clear();
    work->appendRow(new QStandardItem(QStringLiteral("INBOX")));
    work->appendRow(new QStandardItem(QStringLiteral("Drafts")));

    QVERIFY(!sent.isValid());
    QCOMPARE(composite.rowCount(), 2);
    QCOMPARE(childNames(&composite, composite.index(0, 0)),
             QStringList({QStringLiteral("INBOX"), QStringLiteral("Drafts")}));
    QCOMPARE(childNames(&composite, composite.index(1, 0)), QStringList({QStringLiteral("INBOX")}));

    delete work;
    delete home;
}

void AccountsTreeModelTest::testAddRemoveAccounts()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    auto *a = makeAccount({QStringLiteral("INBOX")});
    auto *b = makeAccount({QStringLiteral("INBOX"), QStringLiteral("Sent")});
    auto *c = makeAccount({QStringLiteral("INBOX")});

    composite.addAccount(QStringLiteral("a"), QStringLiteral("A"), a);
    composite.addAccount(QStringLiteral("b"), QStringLiteral("B"), b);
    composite.addAccount(QStringLiteral("c"), QStringLiteral("C"), c);
    QCOMPARE(composite.rowCount(), 3);

    composite.removeAccount(QStringLiteral("b"));
    QCOMPARE(composite.rowCount(), 2);
    QCOMPARE(childNames(&composite, QModelIndex()), QStringList({QStringLiteral("A"), QStringLiteral("C")}));

    // "C" moved from row 2 to row 1; its mailboxes must still resolve to *its* model
    const QModelIndex cRoot = composite.index(1, 0);
    QCOMPARE(composite.accountIdFor(cRoot), QStringLiteral("c"));
    QCOMPARE(composite.sourceModelFor(cRoot), c);
    const QModelIndex cInbox = composite.index(0, 0, cRoot);
    QCOMPARE(composite.accountIdFor(cInbox), QStringLiteral("c"));
    QCOMPARE(composite.mapToSource(cInbox).model(), c);

    // The removed account's model is no longer wired up
    b->appendRow(new QStandardItem(QStringLiteral("Trash")));
    QCOMPARE(composite.rowCount(), 2);

    composite.removeAccount(QStringLiteral("nonexistent"));
    QCOMPARE(composite.rowCount(), 2);

    delete a;
    delete b;
    delete c;
}

void AccountsTreeModelTest::testAccountRootIsNotDroppable()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    auto *work = makeAccount({QStringLiteral("INBOX")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);

    const QModelIndex workRoot = composite.index(0, 0);
    QVERIFY(composite.flags(workRoot) & Qt::ItemIsSelectable);
    QVERIFY(!(composite.flags(workRoot) & Qt::ItemIsDropEnabled));

    // A mailbox keeps whatever the source model offers
    const QModelIndex inbox = composite.index(0, 0, workRoot);
    QCOMPARE(composite.flags(inbox), work->flags(composite.mapToSource(inbox)));

    delete work;
}

void AccountsTreeModelTest::testSourceModelDestroyed()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    auto *work = makeAccount({QStringLiteral("INBOX"), QStringLiteral("Sent")});
    auto *home = makeAccount({QStringLiteral("INBOX")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);
    composite.addAccount(QStringLiteral("account-1"), QStringLiteral("Home"), home);
    QCOMPARE(composite.accountCount(), 2);

    // Exactly what removing an account does: the ImapAccess is deleted, taking every
    // model it owns with it, while this composite still has a branch on one of them
    delete work;

    QCOMPARE(composite.accountCount(), 1);
    QCOMPARE(childNames(&composite, QModelIndex()), QStringList({QStringLiteral("Home")}));

    // ...and the survivor is intact, at its new row
    const QModelIndex homeRoot = composite.index(0, 0);
    QCOMPARE(composite.accountIdFor(homeRoot), QStringLiteral("account-1"));
    QCOMPARE(composite.sourceModelFor(homeRoot), home);
    QCOMPARE(childNames(&composite, homeRoot), QStringList({QStringLiteral("INBOX")}));

    delete home;
    QCOMPARE(composite.accountCount(), 0);
    QCOMPARE(composite.rowCount(), 0);
}

void AccountsTreeModelTest::testSurvivesDestroyedSourceWithLiveSelection()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    auto *work = makeAccount({QStringLiteral("INBOX")}, {QStringLiteral("Projects")});
    auto *home = makeAccount({QStringLiteral("INBOX")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);
    composite.addAccount(QStringLiteral("account-1"), QStringLiteral("Home"), home);

    // A view would be holding persistent indexes into the branch about to vanish
    QItemSelectionModel selection(&composite);
    const QModelIndex workInbox = composite.index(0, 0, composite.index(0, 0));
    selection.select(workInbox, QItemSelectionModel::Select);
    QPersistentModelIndex doomed(composite.index(0, 0, workInbox));
    QPersistentModelIndex survivor(composite.index(0, 0, composite.index(1, 0)));
    QVERIFY(doomed.isValid());

    delete work;

    QVERIFY(!doomed.isValid());
    QVERIFY(selection.selectedIndexes().isEmpty());
    // The other account's indexes followed it up a row rather than being invalidated
    QVERIFY(survivor.isValid());
    QCOMPARE(survivor.data(Qt::DisplayRole).toString(), QStringLiteral("INBOX"));
    QCOMPARE(composite.accountIdFor(survivor), QStringLiteral("account-1"));

    delete home;
}

void AccountsTreeModelTest::testDeproxifiedIndexTraversesComposite()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    auto *work = makeAccount({QStringLiteral("INBOX")}, {QStringLiteral("Projects")});
    auto *sorted = new QSortFilterProxyModel;
    sorted->setSourceModel(work);
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), sorted);

    // AccountsTreeModel is not a QAbstractProxyModel, so without an explicit case in
    // deproxifiedIndex() the walk would stop here and quietly hand back a composite
    // index -- which every caller would then treat as one of the real model's.
    const QModelIndex inbox = composite.index(0, 0, composite.index(0, 0));
    const QModelIndex resolved = Imap::deproxifiedIndex(inbox);
    QVERIFY(resolved.isValid());
    QCOMPARE(resolved.model(), work);
    QCOMPARE(resolved.data(Qt::DisplayRole).toString(), QStringLiteral("INBOX"));

    // ...and it keeps walking all the way down a nested item
    const QModelIndex projects = composite.index(0, 0, inbox);
    QCOMPARE(Imap::deproxifiedIndex(projects).model(), work);
    QCOMPARE(Imap::deproxifiedIndex(projects).data(Qt::DisplayRole).toString(),
             QStringLiteral("INBOX/Projects"));

    // An account root has no counterpart down there, and says so rather than lying
    QVERIFY(!Imap::deproxifiedIndex(composite.index(0, 0)).isValid());

    delete sorted;
    delete work;
}

void AccountsTreeModelTest::testMailboxFinderRespectsSearchRoot()
{
    AccountsTreeModel composite;
    QAbstractItemModelTester tester(&composite, QAbstractItemModelTester::FailureReportingMode::QtTest);

    // Both accounts have an INBOX, which is the whole point
    auto *work = makeAccount({QStringLiteral("INBOX")});
    auto *home = makeAccount({QStringLiteral("INBOX")});
    composite.addAccount(QStringLiteral("account-0"), QStringLiteral("Work"), work);
    composite.addAccount(QStringLiteral("account-1"), QStringLiteral("Home"), home);

    Imap::Mailbox::MailboxFinder finder(nullptr, &composite);
    QList<QModelIndex> found;
    QObject::connect(&finder, &Imap::Mailbox::MailboxFinder::mailboxFound,
                     [&found](const QString &, const QModelIndex &index) { found.append(index); });

    // Without a root the search would start at the top level, where the rows are
    // accounts and no mailbox name matches at all
    finder.addMailbox(QStringLiteral("INBOX"));
    QTest::qWait(1);
    QCOMPARE(found.size(), 0);

    finder.setSearchRoot(composite.index(1, 0));
    finder.addMailbox(QStringLiteral("INBOX"));
    QTRY_COMPARE(found.size(), 1);

    // The *second* account's INBOX, not the first one which shares its name
    QCOMPARE(composite.accountIdFor(found.first()), QStringLiteral("account-1"));
    QCOMPARE(composite.mapToSource(found.first()).model(), home);

    delete work;
    delete home;
}

QTEST_GUILESS_MAIN(AccountsTreeModelTest)
