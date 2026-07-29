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

#include <QMimeData>

#include "Imap/Model/AccountsTreeModel.h"
#include "Imap/Model/ItemRoles.h"

namespace Imap {
namespace Mailbox {

AccountsTreeModel::AccountsTreeModel(QObject *parent)
    : QAbstractItemModel(parent)
{
}

AccountsTreeModel::~AccountsTreeModel()
{
    for (int i = 0; i < m_accounts.size(); ++i)
        clearNodes(i);
}

void AccountsTreeModel::addAccount(const QString &accountId, const QString &displayName, QAbstractItemModel *mailboxes)
{
    Q_ASSERT(mailboxes);
    Q_ASSERT(accountOf(mailboxes) == -1);

    beginInsertRows(QModelIndex(), m_accounts.size(), m_accounts.size());
    Account account;
    account.id = accountId;
    account.displayName = displayName;
    account.model = mailboxes;
    m_accounts.append(account);
    endInsertRows();

    connectSource(mailboxes);
}

void AccountsTreeModel::removeAccount(const QString &accountId)
{
    int pos = -1;
    for (int i = 0; i < m_accounts.size(); ++i) {
        if (m_accounts[i].id == accountId) {
            pos = i;
            break;
        }
    }
    if (pos == -1)
        return;

    beginRemoveRows(QModelIndex(), pos, pos);
    Account dead = m_accounts.takeAt(pos);
    if (dead.model)
        disconnect(dead.model, nullptr, this, nullptr);
    endRemoveRows();

    // Only now, once the views have been told the subtree is gone: between
    // beginRemoveRows() and endRemoveRows() a view may still call back into
    // parent()/data() for the rows being removed, and those calls dereference the
    // nodes. The accounts which shifted up keep their caches -- nodes identify
    // their account by model pointer, so no position went stale.
    qDeleteAll(dead.nodes);
}

int AccountsTreeModel::accountCount() const
{
    return m_accounts.size();
}

bool AccountsTreeModel::isAccountNode(const QModelIndex &index) const
{
    return index.isValid() && index.model() == this && !index.internalPointer();
}

int AccountsTreeModel::accountOf(const QAbstractItemModel *model) const
{
    if (!model)
        return -1; // never match an account whose source has just been destroyed
    for (int i = 0; i < m_accounts.size(); ++i) {
        if (m_accounts[i].model == model)
            return i;
    }
    return -1;
}

int AccountsTreeModel::accountOf(const QModelIndex &index) const
{
    if (!index.isValid() || index.model() != this)
        return -1;
    if (auto *node = static_cast<AccountsTreeNode *>(index.internalPointer()))
        return accountOf(node->sourceModel);
    // A per-account root item: its row is the account number
    return index.row() >= 0 && index.row() < m_accounts.size() ? index.row() : -1;
}

QString AccountsTreeModel::accountIdFor(const QModelIndex &index) const
{
    const int account = accountOf(index);
    return account == -1 ? QString() : m_accounts[account].id;
}

QAbstractItemModel *AccountsTreeModel::sourceModelFor(const QModelIndex &index) const
{
    const int account = accountOf(index);
    return account == -1 ? nullptr : m_accounts[account].model;
}

AccountsTreeNode *AccountsTreeModel::nodeFor(int account, const QModelIndex &source) const
{
    Q_ASSERT(account >= 0 && account < m_accounts.size());
    Q_ASSERT(source.isValid());

    const QPersistentModelIndex key = source.siblingAtColumn(0);
    auto &nodes = m_accounts[account].nodes;
    auto it = nodes.constFind(key);
    if (it != nodes.constEnd())
        return *it;

    auto *node = new AccountsTreeNode;
    node->sourceModel = m_accounts[account].model;
    node->source = key;
    nodes.insert(key, node);
    return node;
}

QModelIndex AccountsTreeModel::proxyIndexFor(int account, const QModelIndex &sourceIndex) const
{
    if (account < 0 || account >= m_accounts.size())
        return QModelIndex();
    if (!sourceIndex.isValid()) {
        // The account's own root item stands in for the source model's invisible root
        return createIndex(account, 0, nullptr);
    }
    return createIndex(sourceIndex.row(), sourceIndex.column(), nodeFor(account, sourceIndex));
}

QModelIndex AccountsTreeModel::mapToSource(const QModelIndex &proxyIndex) const
{
    if (!proxyIndex.isValid() || proxyIndex.model() != this)
        return QModelIndex();
    auto *node = static_cast<AccountsTreeNode *>(proxyIndex.internalPointer());
    if (!node)
        return QModelIndex(); // an account root item has no source counterpart
    return QModelIndex(node->source).siblingAtColumn(proxyIndex.column());
}

QModelIndex AccountsTreeModel::mapFromSource(const QModelIndex &sourceIndex) const
{
    if (!sourceIndex.isValid())
        return QModelIndex();
    const int account = accountOf(sourceIndex.model());
    if (account == -1)
        return QModelIndex();
    return proxyIndexFor(account, sourceIndex);
}

QModelIndex AccountsTreeModel::index(int row, int column, const QModelIndex &parent) const
{
    if (row < 0 || column < 0 || column >= columnCount(parent))
        return QModelIndex();

    if (!parent.isValid()) {
        return row < m_accounts.size() ? createIndex(row, column, nullptr) : QModelIndex();
    }

    const int account = accountOf(parent);
    if (account == -1 || !m_accounts[account].model)
        return QModelIndex();

    const QModelIndex sourceParent = mapToSource(parent);
    const QModelIndex source = m_accounts[account].model->index(row, column, sourceParent);
    if (!source.isValid())
        return QModelIndex();
    return createIndex(row, column, nodeFor(account, source));
}

QModelIndex AccountsTreeModel::parent(const QModelIndex &child) const
{
    if (!child.isValid() || child.model() != this)
        return QModelIndex();

    auto *node = static_cast<AccountsTreeNode *>(child.internalPointer());
    if (!node)
        return QModelIndex(); // an account root item sits at the top level

    const QModelIndex sourceParent = node->source.parent();
    // An invalid source parent means the mailbox is at the top of its account,
    // so its parent here is that account's root item.
    return proxyIndexFor(accountOf(node->sourceModel), sourceParent);
}

int AccountsTreeModel::rowCount(const QModelIndex &parent) const
{
    if (!parent.isValid())
        return m_accounts.size();
    if (parent.column() > 0)
        return 0;

    const int account = accountOf(parent);
    if (account == -1 || !m_accounts[account].model)
        return 0;
    return m_accounts[account].model->rowCount(mapToSource(parent));
}

int AccountsTreeModel::columnCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    // Every mailbox model in use here is single-column; keeping this constant
    // avoids a whole class of proxy bugs around ragged column counts.
    return 1;
}

QVariant AccountsTreeModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.model() != this)
        return QVariant();

    const int account = accountOf(index);
    if (account == -1)
        return QVariant();

    if (isAccountNode(index)) {
        switch (role) {
        case Qt::DisplayRole:
            return m_accounts[account].displayName;
        case RoleAccountId:
            return m_accounts[account].id;
        case RoleAccountDisplayName:
            return m_accounts[account].displayName;
        case RoleIsAccountRoot:
            return true;
        default:
            return QVariant();
        }
    }

    switch (role) {
    case RoleAccountId:
        return m_accounts[account].id;
    case RoleAccountDisplayName:
        return m_accounts[account].displayName;
    case RoleIsAccountRoot:
        return false;
    default:
        return mapToSource(index).data(role);
    }
}

Qt::ItemFlags AccountsTreeModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;
    if (isAccountNode(index)) {
        // Selectable so the account can be made current, but never a drop target:
        // an account root is not a mailbox and cannot receive messages.
        return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    }
    const int account = accountOf(index);
    if (account == -1 || !m_accounts[account].model)
        return Qt::NoItemFlags;
    return m_accounts[account].model->flags(mapToSource(index));
}

QStringList AccountsTreeModel::mimeTypes() const
{
    QStringList res;
    for (const auto &account : m_accounts) {
        if (!account.model)
            continue;
        for (const auto &one : account.model->mimeTypes()) {
            if (!res.contains(one))
                res.append(one);
        }
    }
    return res;
}

QMimeData *AccountsTreeModel::mimeData(const QModelIndexList &indexes) const
{
    if (indexes.isEmpty())
        return nullptr;
    const int account = accountOf(indexes.first());
    if (account == -1)
        return nullptr;

    QModelIndexList sourceIndexes;
    for (const auto &index : indexes) {
        // A drag spanning two accounts has no meaningful single source model
        if (accountOf(index) != account)
            return nullptr;
        const QModelIndex source = mapToSource(index);
        if (source.isValid())
            sourceIndexes.append(source);
    }
    if (sourceIndexes.isEmpty() || !m_accounts[account].model)
        return nullptr;
    return m_accounts[account].model->mimeData(sourceIndexes);
}

bool AccountsTreeModel::dropMimeData(const QMimeData *data, Qt::DropAction action, int row, int column,
                                     const QModelIndex &parent)
{
    const int account = accountOf(parent);
    if (account == -1)
        return false;
    if (isAccountNode(parent) || !m_accounts[account].model)
        return false; // see flags(): an account root is not a mailbox
    return m_accounts[account].model->dropMimeData(data, action, row, column, mapToSource(parent));
}

Qt::DropActions AccountsTreeModel::supportedDropActions() const
{
    Qt::DropActions res = Qt::IgnoreAction;
    for (const auto &account : m_accounts) {
        if (account.model)
            res |= account.model->supportedDropActions();
    }
    return res;
}

void AccountsTreeModel::connectSource(QAbstractItemModel *model)
{
    // An account being removed deletes its ImapAccess and with it every model that
    // account owns, which can happen while this composite still has a branch on one.
    // Drop the branch as the source goes rather than leaving nodes pointing into
    // freed memory. QObject::destroyed fires before the QAbstractItemModel part is
    // gone, so the removal itself is still safe to do here.
    connect(model, &QObject::destroyed, this, [this](QObject *dead) {
        int account = -1;
        for (int i = 0; i < m_accounts.size(); ++i) {
            if (m_accounts[i].model == dead) {
                account = i;
                break;
            }
        }
        if (account == -1)
            return;
        // Forget the pointer *before* removing the row. By the time destroyed() fires
        // the QAbstractItemModel part is already gone, and beginRemoveRows() lets
        // views call straight back in -- mimeTypes(), rowCount() and friends walk
        // every account, and calling a virtual on the dying one crashes. The
        // accessors below all treat a null model as an account with nothing in it.
        const QString accountId = m_accounts[account].id;
        m_accounts[account].model = nullptr;
        removeAccount(accountId);
    });

    connect(model, &QAbstractItemModel::rowsAboutToBeInserted, this, &AccountsTreeModel::onRowsAboutToBeInserted);
    connect(model, &QAbstractItemModel::rowsInserted, this, &AccountsTreeModel::onRowsInserted);
    connect(model, &QAbstractItemModel::rowsAboutToBeRemoved, this, &AccountsTreeModel::onRowsAboutToBeRemoved);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &AccountsTreeModel::onRowsRemoved);
    connect(model, &QAbstractItemModel::rowsAboutToBeMoved, this, &AccountsTreeModel::onRowsAboutToBeMoved);
    connect(model, &QAbstractItemModel::rowsMoved, this, &AccountsTreeModel::onRowsMoved);
    connect(model, &QAbstractItemModel::dataChanged, this, &AccountsTreeModel::onDataChanged);
    connect(model, &QAbstractItemModel::modelAboutToBeReset, this, &AccountsTreeModel::onModelAboutToBeReset);
    connect(model, &QAbstractItemModel::modelReset, this, &AccountsTreeModel::onModelReset);
    connect(model, &QAbstractItemModel::layoutAboutToBeChanged, this, &AccountsTreeModel::onLayoutAboutToBeChanged);
    connect(model, &QAbstractItemModel::layoutChanged, this, &AccountsTreeModel::onLayoutChanged);
}

void AccountsTreeModel::clearNodes(int account)
{
    auto &nodes = m_accounts[account].nodes;
    qDeleteAll(nodes);
    nodes.clear();
}

void AccountsTreeModel::purgeDeadNodes(int account)
{
    auto &nodes = m_accounts[account].nodes;
    for (auto it = nodes.begin(); it != nodes.end(); /* nothing */) {
        // The source model invalidates its persistent indexes for removed rows,
        // so this is exactly the set of nodes which can no longer be reached.
        if (it.value()->source.isValid()) {
            ++it;
        } else {
            delete it.value();
            it = nodes.erase(it);
        }
    }
}

void AccountsTreeModel::onRowsAboutToBeInserted(const QModelIndex &parent, int first, int last)
{
    const int account = accountOf(qobject_cast<QAbstractItemModel *>(sender()));
    if (account == -1)
        return;
    beginInsertRows(proxyIndexFor(account, parent), first, last);
}

void AccountsTreeModel::onRowsInserted()
{
    endInsertRows();
}

void AccountsTreeModel::onRowsAboutToBeRemoved(const QModelIndex &parent, int first, int last)
{
    const int account = accountOf(qobject_cast<QAbstractItemModel *>(sender()));
    if (account == -1)
        return;
    beginRemoveRows(proxyIndexFor(account, parent), first, last);
}

void AccountsTreeModel::onRowsRemoved()
{
    endRemoveRows();
    const int account = accountOf(qobject_cast<QAbstractItemModel *>(sender()));
    if (account != -1)
        purgeDeadNodes(account);
}

void AccountsTreeModel::onRowsAboutToBeMoved(const QModelIndex &srcParent, int srcFirst, int srcLast,
                                             const QModelIndex &destParent, int destRow)
{
    const int account = accountOf(qobject_cast<QAbstractItemModel *>(sender()));
    if (account == -1)
        return;
    beginMoveRows(proxyIndexFor(account, srcParent), srcFirst, srcLast,
                  proxyIndexFor(account, destParent), destRow);
}

void AccountsTreeModel::onRowsMoved()
{
    endMoveRows();
}

void AccountsTreeModel::onDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles)
{
    const int account = accountOf(qobject_cast<QAbstractItemModel *>(sender()));
    if (account == -1)
        return;
    emit dataChanged(proxyIndexFor(account, topLeft), proxyIndexFor(account, bottomRight), roles);
}

void AccountsTreeModel::onModelAboutToBeReset()
{
    // A source reset invalidates every index below that account. Modelling it as a
    // removal of the account's whole subtree would preserve the other accounts'
    // expansion state, but cannot be done safely because the source refuses to be
    // queried while it is resetting. A full reset is correct; the cost is that the
    // other accounts collapse too.
    beginResetModel();
}

void AccountsTreeModel::onModelReset()
{
    const int account = accountOf(qobject_cast<QAbstractItemModel *>(sender()));
    if (account != -1)
        clearNodes(account);
    endResetModel();
}

void AccountsTreeModel::onLayoutAboutToBeChanged(const QList<QPersistentModelIndex> &parents,
                                                 QAbstractItemModel::LayoutChangeHint hint)
{
    const int account = accountOf(qobject_cast<QAbstractItemModel *>(sender()));
    if (account == -1)
        return;

    QList<QPersistentModelIndex> proxyParents;
    proxyParents.reserve(parents.size());
    for (const auto &one : parents)
        proxyParents.append(proxyIndexFor(account, one));
    emit layoutAboutToBeChanged(proxyParents, hint);

    // Record which node each of our persistent indexes stands for. The nodes hold
    // persistent source indexes, so by the time layoutChanged arrives the source
    // will have fixed those up for us and the new row can simply be read back.
    auto &pending = m_accounts[account].pendingLayoutChange;
    pending.clear();
    const auto persistent = persistentIndexList();
    for (const auto &one : persistent) {
        if (accountOf(one) != account)
            continue;
        if (auto *node = static_cast<AccountsTreeNode *>(one.internalPointer()))
            pending.append(qMakePair(one, node));
    }
}

void AccountsTreeModel::onLayoutChanged(const QList<QPersistentModelIndex> &parents,
                                        QAbstractItemModel::LayoutChangeHint hint)
{
    const int account = accountOf(qobject_cast<QAbstractItemModel *>(sender()));
    if (account == -1)
        return;

    auto &pending = m_accounts[account].pendingLayoutChange;
    for (const auto &one : pending) {
        const QModelIndex from = one.first;
        AccountsTreeNode *node = one.second;
        const QModelIndex to = node->source.isValid()
                ? createIndex(node->source.row(), from.column(), node)
                : QModelIndex();
        if (from != to)
            changePersistentIndex(from, to);
    }
    pending.clear();
    purgeDeadNodes(account);

    QList<QPersistentModelIndex> proxyParents;
    proxyParents.reserve(parents.size());
    for (const auto &one : parents)
        proxyParents.append(proxyIndexFor(account, one));
    emit layoutChanged(proxyParents, hint);
}

}
}
