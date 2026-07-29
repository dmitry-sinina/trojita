/* Copyright (C) 2006 - 2014 Jan Kundrát <jkt@flaska.net>
   Copyright (C) 2012        Mohammed Nafees <nafees.technocool@gmail.com>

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
#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>
#include <QHash>
#include <QPointer>
#include <QTabWidget>
#include <QSettings>
#include "ui_EditIdentity.h"
#include "ui_EditFavoriteTag.h"
#include "ui_SettingsCachePage.h"
#include "ui_SettingsFavoriteTagsPage.h"
#include "ui_SettingsGeneralPage.h"
#include "ui_SettingsImapPage.h"
#include "ui_SettingsOutgoingPage.h"
#include "Common/AccountSettings.h"
#include "Composer/SenderIdentitiesModel.h"
#include "Imap/Model/AccountsManager.h"
#include "Imap/Model/FavoriteTagsModel.h"
#include "Plugins/PasswordPlugin.h"

class QCheckBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTableView;
class QListWidget;
class QListWidgetItem;
class QStackedWidget;
class QComboBox;
class QDataWidgetMapper;
class QLineEdit;
class QRadioButton;
class QSpinBox;
class QTabWidget;

namespace Composer
{
class SenderIdentitiesModel;
}

namespace Plugins
{
class PluginManager;
}

namespace UiUtils {
class PasswordWatcher;
}

namespace Imap {
class ImapAccess;
}

namespace MSA {
class Account;
}

namespace Gui
{
class MainWindow;
class SettingsDialog;

/** @short Common interface for any page of the settings dialogue */
class ConfigurationWidgetInterface {
public:
    virtual void save(QSettings &s) = 0;
    virtual QWidget *asWidget() = 0;
    virtual bool checkValidity() const = 0;
    virtual bool passwordFailures(QString &message) const = 0;
};


/** @short What an account *is*: its name, and getting rid of it

The first tab of an account's page. Managing one account belongs with that account
rather than in a corner of the window, which is why the sidebar keeps only "Add
Account".
*/
class AccountPage : public QWidget, public ConfigurationWidgetInterface
{
    Q_OBJECT
public:
    /** @short @p account must be non-null and outlive this page */
    AccountPage(SettingsDialog *parent, MainWindow *mainWindow, Imap::ImapAccess *account);
    void save(QSettings &s) override;
    QWidget *asWidget() override;
    bool checkValidity() const override;
    bool passwordFailures(QString &message) const override;

private slots:
    /** @short Required by SettingsDialog::registerPage(), which invokes it by name */
    void updateWidgets();
    void nameEdited();
    void removeClicked();

private:
    SettingsDialog *m_parent;
    MainWindow *m_mainWindow;
    /** @short The account this page belongs to, for its whole life */
    const QString m_accountId;
    QLineEdit *m_name;
    QLabel *m_serverSummary;
    QPushButton *m_remove;

    AccountPage(const AccountPage &) = delete;
    AccountPage &operator=(const AccountPage &) = delete;

signals:
    void saved();
    void widgetsUpdated();
};

/** @short The sender identities of one account

Split out of GeneralPage: identities belong to an account now, so they belong under
that account rather than among the application-wide options.
*/
class IdentitiesPage : public QWidget, public ConfigurationWidgetInterface
{
    Q_OBJECT
public:
    /** @short @p account must be non-null and outlive this page */
    IdentitiesPage(SettingsDialog *parent, MainWindow *mainWindow, Imap::ImapAccess *account);
    void save(QSettings &s) override;
    QWidget *asWidget() override;
    bool checkValidity() const override;
    bool passwordFailures(QString &message) const override;

private slots:
    void updateWidgets();
    void moveIdentityBy(const int offset);
    void addButtonClicked();
    void editButtonClicked();
    void deleteButtonClicked();

private:
    SettingsDialog *m_parent;
    MainWindow *m_mainWindow;
    /** @short Both belong to the account this page belongs to, for its whole life */
    Common::AccountSettings *const m_accountSettings;
    Composer::SenderIdentitiesModel *const m_identitiesModel;
    QTableView *m_view;
    QPushButton *m_addButton;
    QPushButton *m_editButton;
    QPushButton *m_deleteButton;
    QPushButton *m_upButton;
    QPushButton *m_downButton;

    IdentitiesPage(const IdentitiesPage &) = delete;
    IdentitiesPage &operator=(const IdentitiesPage &) = delete;

signals:
    void saved();
    void widgetsUpdated();
};

class FavoriteTagsPage : public QScrollArea, Ui_FavoriteTagsPage, public ConfigurationWidgetInterface
{
    Q_OBJECT
public:
    FavoriteTagsPage(SettingsDialog *parent, QSettings &s, Imap::Mailbox::FavoriteTagsModel *favoriteTagsModel);
    void save(QSettings &s) override;
    QWidget *asWidget() override;
    bool checkValidity() const override;
    bool passwordFailures(QString &message) const override;

private slots:
    void updateWidgets();
    void moveTagBy(const int offset);
    void addButtonClicked();
    void editButtonClicked();
    void deleteButtonClicked();

private:
    Imap::Mailbox::FavoriteTagsModel *m_favoriteTagsModel;
    SettingsDialog *m_parent;

    FavoriteTagsPage(const FavoriteTagsPage &) = delete;
    FavoriteTagsPage &operator=(const FavoriteTagsPage &) = delete;

signals:
    void saved();
    void widgetsUpdated();
};

class GeneralPage : public QScrollArea, Ui_GeneralPage, public ConfigurationWidgetInterface
{
    Q_OBJECT
public:
    GeneralPage(SettingsDialog *parent, QSettings &s);
    void save(QSettings &s) override;
    QWidget *asWidget() override;
    bool checkValidity() const override;
    bool passwordFailures(QString &message) const override;

private slots:
    void updateWidgets();
    void passwordPluginChanged();

private:
    SettingsDialog *m_parent;

    GeneralPage(const GeneralPage &); // don't implement
    GeneralPage &operator=(const GeneralPage &); // don't implement

signals:
    void saved();
    void reloadPasswords();
    void widgetsUpdated();
};

class EditIdentity : public QDialog, Ui_EditIdentity
{
    Q_OBJECT
public:
    EditIdentity(QWidget *parent, Composer::SenderIdentitiesModel *identitiesModel, const QModelIndex &currentIndex);
    void setDeleteOnReject(const bool reject = true);

public slots:
    void enableButton();
    void onReject();

private:
    Composer::SenderIdentitiesModel *m_identitiesModel;
    QDataWidgetMapper *m_mapper;
    bool m_deleteOnReject;

    EditIdentity(const EditIdentity &); // don't implement
    EditIdentity &operator=(const EditIdentity &); // don't implement

signals:
    void saved();
    void widgetsUpdated();
};

class EditFavoriteTag : public QDialog, Ui_EditFavoriteTag
{
    Q_OBJECT
public:
    EditFavoriteTag(QWidget *parent, Imap::Mailbox::FavoriteTagsModel *favoriteTagsModel, const QModelIndex &currentIndex);
    void setDeleteOnReject(const bool reject = true);

public slots:
    void tryEnableButton();
    void onAccept();
    void onReject();
    void colorButtonClick();

private:
    Imap::Mailbox::FavoriteTagsModel *m_favoriteTagsModel;
    const QModelIndex currentIndex; // index of the edited item in model
    bool m_deleteOnReject;
    QString name();
    QString color();
    void setColorButtonColor(const QString color);

    EditFavoriteTag(const EditFavoriteTag &) = delete;
    EditFavoriteTag &operator=(const EditFavoriteTag &) = delete;

signals:
    void saved();
    void widgetsUpdated();
};


class OutgoingPage : public QScrollArea, Ui_OutgoingPage, public ConfigurationWidgetInterface
{
    Q_OBJECT
public:
    /** @short @p account must be non-null and outlive this page */
    OutgoingPage(SettingsDialog *parent, Imap::ImapAccess *account);
    void save(QSettings &s) override;
    QWidget *asWidget() override;
    bool checkValidity() const override;
    bool passwordFailures(QString &message) const override;

private slots:
    void slotSetSubmissionMethod();
    void updateWidgets();
    void slotSetPassword();
    void showPortWarning(const QString &warning);
    void setPortByText(const QString &text);

private:

    enum { NETWORK, SENDMAIL, IMAP_SENDMAIL };
    enum Encryption { SMTP, SMTP_STARTTLS, SSMTP };

    SettingsDialog *m_parent;
    /** @short Both belong to the account this page belongs to, for its whole life */
    UiUtils::PasswordWatcher *m_pwWatcher;
    MSA::Account *m_smtpAccountSettings;

    OutgoingPage(const OutgoingPage &); // don't implement
    OutgoingPage &operator=(const OutgoingPage &); // don't implement

signals:
    void saved();
    void widgetsUpdated();
};

class ImapPage : public QScrollArea, Ui_ImapPage, public ConfigurationWidgetInterface
{
    Q_OBJECT
public:
    /** @short @p account must be non-null and outlive this page */
    ImapPage(SettingsDialog *parent, Imap::ImapAccess *account);
    void save(QSettings &s) override;
    QWidget *asWidget() override;
    bool checkValidity() const override;
    bool passwordFailures(QString &message) const override;

private:
    enum { NETWORK, PROCESS };
    enum Encryption { NONE, STARTTLS, SSL };
    SettingsDialog *m_parent;
    /** @short Everything on this page belongs to this one account, for its whole life */
    Imap::ImapAccess *const m_account;
    Common::AccountSettings *const m_accountSettings;
    UiUtils::PasswordWatcher *const m_pwWatcher;
    void loadFromAccount();
    quint16 m_imapPort;
    bool m_imapStartTls;

private slots:
    void updateWidgets();
    void maybeShowPortWarning();
    void changePort();
    void slotSetPassword();

private:
    ImapPage(const ImapPage &); // don't implement
    ImapPage &operator=(const ImapPage &); // don't implement

signals:
    void saved();
    void widgetsUpdated();
};

class CachePage : public QScrollArea, Ui_CachePage, public ConfigurationWidgetInterface
{
    Q_OBJECT
public:
    /** @short @p account must be non-null and outlive this page */
    CachePage(QWidget *parent, Imap::ImapAccess *account);
    void save(QSettings &s) override;
    QWidget *asWidget() override;
    bool checkValidity() const override;
    bool passwordFailures(QString &message) const override;

private:
    /** @short Everything on this page belongs to this one account, for its whole life */
    Common::AccountSettings *const m_accountSettings;
    void loadFromAccount();
    QCheckBox *startOffline;

private slots:
    void updateWidgets();

private:
    CachePage(const CachePage &); // don't implement
    CachePage &operator=(const CachePage &); // don't implement

signals:
    void saved();
    void widgetsUpdated();
};

/** @short Everything configurable about one account, as tabs

Exists for exactly as long as the account it configures. That is the point: a page
bound to an account which has been deleted, or to no account at all, is the shape
every crash in this dialogue has had. Here there is no such state to be in -- the
account is handed to each tab at construction and outlives it, so no page has to
ask whether it has one.
*/
class AccountTabs : public QTabWidget
{
    Q_OBJECT
public:
    AccountTabs(SettingsDialog *parent, MainWindow *mainWindow, Imap::ImapAccess *account);
    QString accountId() const { return m_accountId; }
    /** @short The tabs, for the dialogue's save/validate pass */
    QVector<ConfigurationWidgetInterface *> pages() const { return m_pages; }

private:
    const QString m_accountId;
    QVector<ConfigurationWidgetInterface *> m_pages;

    AccountTabs(const AccountTabs &) = delete;
    AccountTabs &operator=(const AccountTabs &) = delete;
};


class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    SettingsDialog(MainWindow *parent, Imap::Mailbox::FavoriteTagsModel *favoriteTagsModel, QSettings *settings);

    Plugins::PluginManager *pluginManager();
    /** @short The window this dialog configures */
    MainWindow *mainWindowRef() const { return mainWindow; }
    Imap::ImapAccess* imapAccess();

    void setOriginalPlugins(const QString &passwordPlugin, const QString &addressBookPlugin, const QString& spellcheckerPlugin);

    /** @short Open comfortably larger than the tightest fit

    The layout's own preferred size is the smallest which technically works, which
    leaves the longer pages opening with scrollbars. Starting bigger avoids that; the
    dialog is still freely resizable, and nothing here depends on the size.
    */
    QSize sizeHint() const override;

    static QString warningStyleSheet;

signals:
    void reloadPasswordsRequested();

public slots:
    void accept() override;
    void reject() override;
private slots:
    void adjustSizeToScrollAreas();
    void slotAccept();
private:
    MainWindow *mainWindow;
    QDialogButtonBox *buttons;
    /** @short The sections on the left: application-wide ones, a rule, then the accounts

    A flat list on purpose -- one level, so a plain QListWidget rather than a tree.
    */
    QListWidget *m_sections;
    QPushButton *m_addAccount;
    /** @short The page for whichever section is selected */
    QStackedWidget *m_pageStack;
    QVector<ConfigurationWidgetInterface*> pages;
    Imap::Mailbox::FavoriteTagsModel *m_favoriteTags;
    QSettings *m_settings;
    int m_saveSignalCount;
    QString m_originalPasswordPlugin;
    QString m_originalAddressbookPlugin;
    QString m_originalSpellcheckerPlugin;

    SettingsDialog(const SettingsDialog &); // don't implement
    SettingsDialog &operator=(const SettingsDialog &); // don't implement

    /** @short Remember a page for save/validate, without placing it anywhere */
    void registerPage(ConfigurationWidgetInterface *page);
    /** @short Stop saving and validating @p page, which is about to be destroyed */
    void unregisterPage(ConfigurationWidgetInterface *page);
    /** @short Bring @p page on screen, sidebar selection and all */
    void showPage(ConfigurationWidgetInterface *page);
    /** @short Register a page and give it its own entry in the stack; returns its index */
    int addPage(ConfigurationWidgetInterface *page);
    /** @short (Re)build the sidebar, keeping the selection where it can */
    void buildSectionList(const QString &selectAccountId = QString());
    /** @short Guards buildSectionList() against re-entering itself

    Rebuilding changes the selection, which re-points the pages, which can emit the
    very signals that ask for a rebuild.
    */
    bool m_rebuildingSections = false;
    void sectionChanged();
    void addAccountClicked();
public:
    /** @short Forget an account, with confirmation; called from its own page */
    void removeAccount(const QString &accountId);
    /** @short Re-read the sidebar after an account was renamed on its own page */
    void refreshSectionList() { buildSectionList(); }
private:
    /** @short The account behind the selected row, or a null string for a global section */
    QString selectedSidebarAccount() const;

    /** @short The tabs for @p accountId, building them the first time they are needed

    Returns nullptr if there is no such account.
    */
    AccountTabs *accountTabsFor(const QString &accountId);
    /** @short Destroy the tabs of an account which is about to be deleted

    They hold pointers into the ImapAccess -- its settings, its password watcher --
    so they cannot outlive it. Nothing of theirs is saved on the way out: the account
    is going, and writing to it would be writing to something about to be freed.
    */
    void accountAboutToVanish(const QString &accountId);

    GeneralPage *m_generalPage;
    /** @short The tabs of each account whose settings have been opened */
    QHash<QString, AccountTabs *> m_accountPages;
    int m_generalIndex = -1;
    int m_favoriteTagsIndex = -1;
};

}

#endif // SETTINGSDIALOG_H
