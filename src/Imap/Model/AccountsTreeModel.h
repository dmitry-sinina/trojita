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

#ifndef IMAP_MODEL_ACCOUNTSTREEMODEL_H
#define IMAP_MODEL_ACCOUNTSTREEMODEL_H

#include <QAbstractItemModel>
#include <QHash>
#include <QList>
#include <QPersistentModelIndex>

namespace Imap {
namespace Mailbox {

/** @short One item of the composite tree

Only ever allocated for mailbox rows; the per-account root rows are encoded with
a null internalPointer() because their row already identifies them.
*/
struct AccountsTreeNode {
    /** @short The mailbox model this item came from

    Deliberately the model pointer rather than a position in
    AccountsTreeModel::m_accounts: removing an account shifts every later account
    down, and a stored position would silently go stale in every node below them.
    */
    QAbstractItemModel *sourceModel;
    /** @short The corresponding item of that account's source model, always at column 0

    Persistent on purpose: the source model keeps it up-to-date across its own
    insertions, removals and layout changes, which is what makes this proxy's
    persistent-index handling tractable.
    */
    QPersistentModelIndex source;
};

/** @short Merge the mailbox trees of several accounts below per-account root items

This is *not* a QAbstractProxyModel: that class supports exactly one source model.
Because of that, Imap::deproxifiedIndex() cannot walk through this model on its
own and has an explicit case for it -- see Imap/Model/Utils.cpp.

Each account contributes one top-level row; that row's children are the account's
mailboxes, mapped one-to-one from the source model supplied to addAccount().
*/
class AccountsTreeModel : public QAbstractItemModel
{
    Q_OBJECT
public:
    explicit AccountsTreeModel(QObject *parent = nullptr);
    ~AccountsTreeModel() override;

    /** @short Append an account, showing @p mailboxes below a root item named @p displayName */
    void addAccount(const QString &accountId, const QString &displayName, QAbstractItemModel *mailboxes);
    /** @short Drop the account previously added under @p accountId, if any */
    void removeAccount(const QString &accountId);
    int accountCount() const;

    /** @short Is this one of the per-account root items rather than a mailbox? */
    bool isAccountNode(const QModelIndex &index) const;
    /** @short The account owning @p index, or a null string if it belongs to another model */
    QString accountIdFor(const QModelIndex &index) const;
    /** @short The mailbox model of the account owning @p index */
    QAbstractItemModel *sourceModelFor(const QModelIndex &index) const;

    /** @short Map to the corresponding index of the owning account's mailbox model

    Returns an invalid index for the per-account root items, which have no source
    counterpart.
    */
    QModelIndex mapToSource(const QModelIndex &proxyIndex) const;
    /** @short Map an index of any of the registered mailbox models back into this one */
    QModelIndex mapFromSource(const QModelIndex &sourceIndex) const;

    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    bool dropMimeData(const QMimeData *data, Qt::DropAction action, int row, int column,
                      const QModelIndex &parent) override;
    Qt::DropActions supportedDropActions() const override;

private:
    struct Account {
        QString id;
        QString displayName;
        QAbstractItemModel *model;
        /** @short Node cache, keyed by the column-0 source index; owns the nodes

        Mutable because index() and parent() are const but have to allocate nodes
        for items the view asks about for the first time.
        */
        mutable QHash<QPersistentModelIndex, AccountsTreeNode *> nodes;
        /** @short Bookkeeping between layoutAboutToBeChanged and layoutChanged */
        QList<QPair<QModelIndex, AccountsTreeNode *>> pendingLayoutChange;
    };

    int accountOf(const QAbstractItemModel *model) const;
    int accountOf(const QModelIndex &index) const;
    AccountsTreeNode *nodeFor(int account, const QModelIndex &source) const;
    QModelIndex proxyIndexFor(int account, const QModelIndex &sourceIndex) const;
    void connectSource(QAbstractItemModel *model);
    void purgeDeadNodes(int account);
    void clearNodes(int account);

    void onRowsAboutToBeInserted(const QModelIndex &parent, int first, int last);
    void onRowsInserted();
    void onRowsAboutToBeRemoved(const QModelIndex &parent, int first, int last);
    void onRowsRemoved();
    void onRowsAboutToBeMoved(const QModelIndex &srcParent, int srcFirst, int srcLast,
                              const QModelIndex &destParent, int destRow);
    void onRowsMoved();
    void onDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles);
    void onModelAboutToBeReset();
    void onModelReset();
    void onLayoutAboutToBeChanged(const QList<QPersistentModelIndex> &parents,
                                  QAbstractItemModel::LayoutChangeHint hint);
    void onLayoutChanged(const QList<QPersistentModelIndex> &parents,
                         QAbstractItemModel::LayoutChangeHint hint);

    QList<Account> m_accounts;
};

}
}

#endif // IMAP_MODEL_ACCOUNTSTREEMODEL_H
