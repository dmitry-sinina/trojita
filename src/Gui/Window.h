/* Copyright (C) 2006 - 2015 Jan Kundrát <jkt@kde.org>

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

#ifndef TROJITA_WINDOW_H
#define TROJITA_WINDOW_H

#include <QMainWindow>
#include <QModelIndex>
#include <QPointer>
#include <QConcatenateTablesProxyModel>
#include <QHash>
#include <QSet>
#include <QSystemTrayIcon>

#include "configure.cmake.h"
#include "Common/AccountSettings.h"
#include "Composer/Recipients.h"
#include "Imap/ConnectionState.h"
#include "Imap/Model/AccountsManager.h"
#include "Imap/Model/AccountsTreeModel.h"
#include "Imap/Model/ImapAccess.h"
#include "Imap/Model/Cache.h"
#include "MessageActionHandler.h"

class QAuthenticator;
class QCloseEvent;
class QItemSelection;
class QLabel;
class QMessageBox;
class QModelIndex;
class QScrollArea;
class QSettings;
class QSplitter;
class QSslCertificate;
class QSslError;
class QStackedWidget;
class QToolButton;
class QTreeView;

namespace Composer
{
class SenderIdentitiesModel;
}

namespace Imap
{

class ImapAccess;

namespace Mailbox
{

class Model;
class PrettyMailboxModel;
class ThreadingMsgListModel;
class PrettyMsgListModel;
class FavoriteTagsModel;

}
}

namespace Plugins
{
class PluginManager;
}

namespace MSA
{
class MSAFactory;
}
namespace Gui
{

class CompleteMessageWidget;
class ComposeWidget;
class MailBoxTreeView;
class MessageListWidget;
class ProtocolLoggerWidget;
class TaskProgressIndicator;

class MainWindow: public QMainWindow
{
    Q_OBJECT
    typedef QList<QPair<Composer::RecipientKind,QString> > RecipientsType;

    typedef enum { LAYOUT_COMPACT, LAYOUT_WIDE, LAYOUT_ONE_AT_TIME } LayoutMode;
public:
    MainWindow(QSettings *settings);
    void showMainWindow();
    QSize sizeHint() const override;

    Imap::Mailbox::Model *imapModel() const;

    /** @short Every account's identities in one flat list, for the From dropdown

    Which account a row belongs to is recovered with accountForIdentity(); that is
    what makes picking a From address enough to know where the mail goes out.
    */
    QAbstractItemModel *allSenderIdentities() { return m_allSenderIdentities; }
    /** @short The identities owned by @p accountId */
    Composer::SenderIdentitiesModel *senderIdentitiesModel(const QString &accountId);
    /** @short Give @p accountId an identities model if it has none yet

    Called for every account at startup and for each one created afterwards, so that
    "the account exists" and "its identities can be edited" are never out of step.
    */
    void adoptIdentitiesOf(const QString &accountId);
    /** @short Put every account's identities back to what is on disk */
    void reloadIdentitiesFromSettings();
    /** @short The identities of the account currently being shown

    For the reply logic, which reasons about the message on screen and therefore
    about the account that message belongs to.
    */
    Composer::SenderIdentitiesModel *senderIdentitiesModel();
    /** @short The account owning the identity at @p row of allSenderIdentities() */
    Imap::ImapAccess *accountForIdentity(const QModelIndex &index) const;
    Imap::Mailbox::FavoriteTagsModel *favoriteTagsModel() { return m_favoriteTags; }
    Plugins::PluginManager *pluginManager() { return m_pluginManager; }
    QSettings *settings() const { return m_settings; }
    /** @short Settings of the account currently being shown

    Valid only once m_imapAccess exists, i.e. everywhere except very early in the
    constructor. Use settings() for anything which belongs to the application
    rather than to one account.
    */
    /** @short Settings of the account being shown, or nullptr when none is configured */
    Common::AccountSettings *accountSettings() const { return m_imapAccess ? m_imapAccess->settings() : nullptr; }
    /** @short Build a mail submission agent for @p account

    Per account, because which server outgoing mail goes through, and which
    credentials it uses, are properties of the account -- not of whichever one the
    window happens to be showing when the composer is opened.
    */
    MSA::MSAFactory *msaFactory(Imap::ImapAccess *account);

    /** @short The account currently being shown

    Only one account is displayed for now, even though AccountsManager may hold
    several; the tree which shows all of them at once is still to come.
    */
    Imap::ImapAccess *imapAccess() const;
    /** @short Is any account configured at all?

    False after the user deletes the last one. Everything which needs an account to
    mean anything is disabled in that state -- see updateActionsOnlineOffline().
    */
    bool hasAccount() const { return m_imapAccess != nullptr; }
    Imap::AccountsManager *accountsManager() const { return m_accountsManager; }

    /** @short The account which owns @p index, or nullptr if it resolves to none

    Works for an index from any of the models, because Imap::deproxifiedIndex()
    knows how to walk both the per-account proxy chains and AccountsTreeModel, and
    every model is parented to its ImapAccess.
    */
    Imap::ImapAccess *accountForIndex(const QModelIndex &index) const;
    /** @short The Imap::Mailbox::Model behind @p index, or nullptr

    Use this instead of imapModel() for anything driven by a selection: with several
    accounts in one tree the selected item need not belong to the shown account, and
    handing such an index to the wrong Model resolves it against the wrong tree.
    */
    Imap::Mailbox::Model *imapModelForIndex(const QModelIndex &index) const;

    void enableLoggingToDisk();

    /** @short Wire up the signals which must be live for *every* account

    Authentication, SSL decisions, errors and the protocol log all have to work
    whether or not the account is the one being shown; only the message list and
    friends follow the current account.
    */
    void connectAccountSignals(Imap::ImapAccess *account);

    /** @short Show a different account: rebind everything which follows the current one

    Safe to call with the account already shown; it simply rebinds. Everything wired
    here uses m_currentAccountBindings as its context object, so the previous
    account's connections are dropped wholesale rather than one at a time.
    */
    void setCurrentAccount(Imap::ImapAccess *account);

    /** @short Let go of an account which is about to be deleted

    Connected to AccountsManager::accountAboutToBeRemoved, which fires while the
    account is still whole. Everything the window holds on its behalf -- the current
    bindings, its branch of the tree, its proxy, its protocol-log registration --
    has to go before its models do.
    */
    void forgetAccount(const QString &accountId);

    static QWidget *messageSourceWidget(const QModelIndex &message);

    void registerComposeWindow(ComposeWidget* widget);

public slots:
    void slotComposeMailUrl(const QUrl &url);
    void slotComposeMail();
    void invokeContactEditor();
protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *o, QEvent *e) override;
private slots:
    void showContextMenuMboxTree(const QPoint &position);
    void showContextMenuMsgListTree(const QPoint &position);
    void slotReloadMboxList();
    void slotResyncMbox();
    void alertReceived(const QString &message);
    /** @short Apply a network policy the user asked for, to every account

    The switch says what connectivity *the user* has, not what one account is doing,
    so it applies to all of them at once -- and, crucially, nothing but the user
    moves it. See D6 in docs/multiaccount.md.
    */
    void setDesiredNetworkPolicy(const Imap::Mailbox::NetworkPolicy policy);
    void networkPolicyOffline();
    void networkPolicyExpensive();
    void networkPolicyOnline();
    void slotShowSettings();
    void slotShowImapInfo();
    void slotExpunge();
    void imapError(const QString &message);
    void networkError(const QString &message);
    void cacheError(const QString &message);
    void authenticationRequested(Imap::ImapAccess *account);
    void authenticationContinue(Imap::ImapAccess *account, const QString &pass,
                                const QString &errorMessage = QString());
    void checkSslPolicy(Imap::ImapAccess *account);
    void slotManageContact(const QUrl &url);
    void slotEditDraft();
    void slotReplyTo();
    void slotReplyAllButMe();
    void slotReplyAll();
    void slotReplyList();
    void slotReplyGuess();
    void slotForwardAsAttachment();
    void slotResend();
    void slotUpdateMessageActions();
    void handleTag(const bool checked, const int index);
    void handleMarkAsRead(bool);
    void handleMarkAsDeleted(bool);
    void handleMarkAsFlagged(const bool);
    void handleMarkAsJunk(const bool);
    void handleMarkAsNotJunk(const bool);
    void slotMoveToArchiveFailed(const QString &error);
    void handleMoveToArchive();
    void slotNextUnread();
    void slotPreviousUnread();
    void msgListClicked(const QModelIndex &);
    void openCompleteMessageWidget();
    void slotCreateMailboxBelowCurrent();
    void slotMarkCurrentMailboxRead();
    void slotCreateTopMailbox();
    void slotDeleteCurrentMailbox();
    void handleTrayIconChange();
    /** @short Unread messages in @p account, honouring its own watched-folders setting

    Sets @p anyMailboxes when the account actually has a mailbox list to count, so an
    account which has not synced yet contributes nothing rather than a confident zero.
    */
    int unreadMessageCount(Imap::ImapAccess *account, bool *anyMailboxes) const;
    void slotSubscribeCurrentMailbox();
    void slotShowOnlySubscribed();
    void updateMessageFlags();
    void updateMessageFlagsOf(const QModelIndex &index);
    void scrollMessageUp();
    void slotMessageModelChanged(QAbstractItemModel *model);
    void showConnectionStatus(uint parserId, Imap::ConnectionState state);
    void slotShowLinkTarget(const QString &link);
    void slotShowAboutTrojita();

    void slotSaveCurrentMessageBody();
    void slotViewMsgSource();
    void slotViewMsgHeaders();
    void slotThreadMsgList();
    void slotHideRead();
    void slotSortingPreferenceChanged();
    void slotSortingConfirmed(int column, Qt::SortOrder order);
    void slotSearchRequested(const QStringList &searchConditions);
    void slotCapabilitiesUpdated(const QStringList &capabilities);

    void slotMailboxDeleteFailed(const QString &mailbox, const QString &msg);
    void slotMailboxCreateFailed(const QString &mailbox, const QString &msg);
    void slotMailboxSyncFailed(const QString &mailbox, const QString &msg);
    void slotMailboxChanged(const QModelIndex &mailbox);

    void slotDownloadTransferError(const QString &errorString);
    void slotDownloadMessageFileNameRequested(QString *fileName);
    void slotScrollToUnseenMessage();
    void slotScrollToCurrent();
    void slotUpdateWindowTitle();

    void slotLayoutCompact();
    void slotLayoutWide();
    void slotLayoutOneAtTime();
    void saveSizesAndState();
    void saveRawStateSetting(bool enabled);
    void possiblyLoadMessageOnSplittersChanged();
    void updateNetworkIndication();

    void desktopGeometryChanged();

    void slotIconActivated(const QSystemTrayIcon::ActivationReason reason);
    void slotToggleSysTray();

    void slotResetReconnectState();

    void slotPluginsChanged();

    void showStatusMessage(const QString &message);

    void slotFavoriteTagsChanged();

    void recoverDrafts();

protected:
    void resizeEvent(QResizeEvent *) override;

private:
    void reply(const Composer::ReplyMode mode);

    void defineActions();
    void createMenus();
    void createActions();
    void createWidgets();
    void setupModels();

    void nukeModels();
    void connectModelActions();

    void createMailboxBelow(const QModelIndex &index);

    void updateActionsOnlineOffline(bool online);

    void applySizesAndState();
    QString layoutToString(const LayoutMode layout) const;
    void convertSizesAndStateSettings();
    void convertSizesAndStateSetting(const LayoutMode layout);
    QString settingsKeyForLayout(const LayoutMode layout);

    void createSysTray();
    void removeSysTray();

    QModelIndexList translatedSelection() const;

    Imap::AccountsManager *m_accountsManager;
    Imap::ImapAccess *m_imapAccess;
    /** @short Context object owning every connection which follows the current account

    Deleting it drops them all at once, which is far less error-prone than
    remembering to undo each connection by hand when the account changes.
    */
    QObject *m_currentAccountBindings;

    /** @short The mailbox trees of every account, merged under per-account roots */
    Imap::Mailbox::AccountsTreeModel *m_accountsTreeModel;
    /** @short One per account, feeding that account's branch of m_accountsTreeModel

    A list rather than a single pointer because "show only subscribed" is a global
    preference and has to reach every account's branch, not just the shown one.
    */
    QList<Imap::Mailbox::PrettyMailboxModel *> m_prettyMboxModels;
    Imap::Mailbox::PrettyMsgListModel *prettyMsgListModel;
    /** @short One per account; identities belong to the account they send through */
    QHash<QString, Composer::SenderIdentitiesModel *> m_senderIdentities;
    /** @short All of the above, flattened for the composer's From dropdown */
    QConcatenateTablesProxyModel *m_allSenderIdentities;
    Imap::Mailbox::FavoriteTagsModel *m_favoriteTags;

    MailBoxTreeView *mboxTree;
    MessageListWidget *msgListWidget;
    QTreeView *allTree;
    QDockWidget *allDock;
    QTreeView *taskTree;
    QDockWidget *taskDock;
    QTreeView *mailMimeTree;
    QDockWidget *mailMimeDock;

#ifdef TROJITA_HAVE_MSGVIEW
    CompleteMessageWidget *m_messageWidget;
#else
    QLabel *m_messageWidget;
#endif

    ProtocolLoggerWidget *protocolLogger;
    QDockWidget *protocolLoggerDock;

    QPointer<QSplitter> m_mainHSplitter;
    QPointer<QSplitter> m_mainVSplitter;
    QPointer<QStackedWidget> m_mainStack;

    LayoutMode m_layoutMode;
    bool m_skipSavingOfUI;
    QTimer *m_delayedStateSaving;

    QAction *reloadMboxList;
    QAction *reloadAllMailboxes;
    QAction *resyncMbox;
    QAction *netOffline;
    QAction *netExpensive;
    QAction *netOnline;
    QAction *m_netToolbarDefaultAction;
    QAction *exitAction;
    QAction *showFullView;
    QAction *showTaskView;
    QAction *showMimeView;
    QAction *showProtocolLogger;
    QAction *logPersistent;
    QAction *showImapCapabilities;
    QAction *showMenuBar;
    QAction *showToolBar;
    QAction *configSettings;
    QAction *m_oneAtTimeGoBack;
    QAction *composeMail;
    QAction *m_editDraft;
    QAction *m_replyPrivate;
    QAction *m_replyAllButMe;
    QAction *m_replyAll;
    QAction *m_replyList;
    QAction *m_replyGuess;
    QAction *m_forwardAsAttachment;
    QAction *m_resend;
    QAction *expunge;
    QAction *createChildMailbox;
    QAction *createTopMailbox;
    QAction *deleteCurrentMailbox;
    QAction *aboutTrojita;

    QAction *tag1;
    QAction *tag2;
    QAction *tag3;
    QAction *tag4;
    QAction *tag5;
    QAction *tag6;
    QAction *tag7;
    QAction *tag8;
    QAction *tag9;
    QAction *markAsRead;
    QAction *markAsDeleted;
    QAction *markAsFlagged;
    QAction *markAsJunk;
    QAction *markAsNotJunk;
    QAction *moveToArchive;
    QAction *saveWholeMessage;
    QAction *viewMsgSource;
    QAction *viewMsgHeaders;
    QAction *m_nextMessage;
    QAction *m_previousMessage;

    QAction *actionThreadMsgList;
    QAction *actionHideRead;
    QAction *m_actionSortByArrival;
    QAction *m_actionSortByCc;
    QAction *m_actionSortByDate;
    QAction *m_actionSortByFrom;
    QAction *m_actionSortBySize;
    QAction *m_actionSortBySubject;
    QAction *m_actionSortByTo;
    QAction *m_actionSortThreading;
    QAction *m_actionSortNone;
    QAction *m_actionSortAscending;
    QAction *m_actionSortDescending;
    QAction *m_actionLayoutCompact;
    QAction *m_actionLayoutWide;
    QAction *m_actionLayoutOneAtTime;
    QAction *m_actionMarkMailboxAsRead;

    QAction *m_actionSubscribeMailbox;
    QAction *m_actionShowOnlySubscribed;

    QAction *m_actionContactEditor;

    QToolBar *m_mainToolbar;
    QToolButton *m_menuFromToolBar;
    QToolButton *m_replyButton;
    QMenu *m_replyMenu;
    QToolButton *m_composeButton;
    QMenu *m_composeMenu;

    TaskProgressIndicator *busyParsersIndicator;
    QToolButton *networkIndicator;

    /** @short Accounts whose stored password was just rejected, by id

    Per account: one account's bad password must not make every other account
    prompt instead of using its own perfectly good stored one.
    */
    QSet<QString> m_ignoreStoredPassword;

    QSettings *m_settings;
    Plugins::PluginManager *m_pluginManager;
    MessageActionHandler m_msgActionHandler;

    QMessageBox *m_networkErrorMessageBox;

    MainWindow(const MainWindow &); // don't implement
    MainWindow &operator=(const MainWindow &); // don't implement

    QSystemTrayIcon *m_trayIcon;
    QPoint m_headerDragStart;
};

}

#endif
