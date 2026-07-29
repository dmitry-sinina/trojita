/* Copyright (C) 2006 - 2016 Jan Kundrát <jkt@kde.org>
   Copyright (C) 2014        Luke Dashjr <luke+trojita@dashjr.org>
   Copyright (C) 2012        Mohammed Nafees <nafees.technocool@gmail.com>
   Copyright (C) 2013        Pali Rohár <pali.rohar@gmail.com>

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
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDataWidgetMapper>
#include <QDialogButtonBox>
#include <QDebug>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QHeaderView>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QSplitter>
#include <QTimer>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QTabWidget>
#include <QTableView>
#include <QToolTip>
#include <QVBoxLayout>
#include "SettingsDialog.h"
#include "ColoredItemDelegate.h"
#include "Common/InvokeMethod.h"
#include "Common/PortNumbers.h"
#include "Common/SettingsNames.h"
#include "Gui/Util.h"
#include "Gui/Window.h"
#include "Imap/Model/ImapAccess.h"
#include "MSA/Account.h"
#include "Plugins/AddressbookPlugin.h"
#include "Plugins/PasswordPlugin.h"
#include "Plugins/PluginManager.h"
#include "UiUtils/IconLoader.h"
#include "UiUtils/PasswordWatcher.h"
#include "ShortcutHandler/ShortcutHandler.h"

namespace Gui
{

QString SettingsDialog::warningStyleSheet = Util::cssWarningBorder() + QStringLiteral("font-weight: bold;");

/** @short Check a text field for being non empty. If it's empty, show an error to the user. */
template<typename T>
bool checkProblemWithEmptyTextField(T *field, const QString &message)
{
    if (field->text().isEmpty()) {
        QToolTip::showText(field->mapToGlobal(QPoint(10, field->height() / 2)), message, nullptr);
        return true;
    } else {
        return false;
    }
}

namespace {

/** @short Draws the rule which separates the application sections from the accounts

A QListWidget has no notion of a separator, and the sidebar is deliberately one level
deep, so the rule is just an unselectable row which paints itself as a line.
*/
class SidebarDelegate : public QStyledItemDelegate
{
public:
    enum { SeparatorRole = Qt::UserRole + 10 };

    explicit SidebarDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        if (index.data(SeparatorRole).toBool()) {
            painter->save();
            QColor colour = option.palette.color(QPalette::Disabled, QPalette::Text);
            colour.setAlpha(90);
            painter->setPen(colour);
            const int y = option.rect.center().y();
            painter->drawLine(option.rect.left() + 4, y, option.rect.right() - 4, y);
            painter->restore();
            return;
        }
        QStyledItemDelegate::paint(painter, option, index);
    }
};

}

SettingsDialog::SettingsDialog(MainWindow *parent, Imap::Mailbox::FavoriteTagsModel *favoriteTagsModel,
        QSettings *settings):
    QDialog(parent), mainWindow(parent), m_favoriteTags(favoriteTagsModel), m_settings(settings)
{
    setWindowTitle(tr("Settings"));

    QVBoxLayout *layout = new QVBoxLayout(this);

    // A sidebar rather than tabs: with several accounts, each having its own IMAP,
    // SMTP, offline and identity settings, a flat row of tabs cannot show what belongs
    // to what. The tree does: application-wide sections at the top, then one node per
    // account with its own settings underneath.
    auto *splitter = new QSplitter(Qt::Horizontal, this);

    auto *sidebar = new QWidget(splitter);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(0, 0, 0, 0);
    m_sections = new QListWidget(sidebar);
    m_sections->setSelectionMode(QAbstractItemView::SingleSelection);
    m_sections->setMinimumWidth(160);
    m_sections->setItemDelegate(new SidebarDelegate(m_sections));
    sidebarLayout->addWidget(m_sections, 1);

    // Managing the set of accounts belongs with the list of accounts, not on a page
    // of its own
    // Renaming and deleting live on the account's own page, where the account is;
    // only creating one belongs beneath the list
    m_addAccount = new QPushButton(tr("Add Account"), sidebar);
    sidebarLayout->addWidget(m_addAccount);
    connect(m_addAccount, &QAbstractButton::clicked, this, &SettingsDialog::addAccountClicked);

    m_pageStack = new QStackedWidget(splitter);
    splitter->addWidget(sidebar);
    splitter->addWidget(m_pageStack);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter);

    // Application-wide. These two are the only pages which exist unconditionally;
    // everything else belongs to an account and is built with it.
    m_generalPage = new GeneralPage(this, *m_settings);
    m_generalIndex = addPage(m_generalPage);
    m_favoriteTagsIndex = addPage(new FavoriteTagsPage(this, *m_settings, m_favoriteTags));

    // Build the shown account's tabs up front, so that sizeHint() has an account page
    // to measure. The rest are built when their row is first selected.
    if (auto *account = mainWindow->imapAccess())
        accountTabsFor(account->settings()->accountId());

    // Adding, renaming or removing an account changes the sidebar itself
    auto *manager = mainWindow->accountsManager();
    connect(manager, &Imap::AccountsManager::accountAboutToBeRemoved,
            this, &SettingsDialog::accountAboutToVanish);
    connect(manager, &Imap::AccountsManager::accountAdded, this, [this](const QString &) { buildSectionList(); });
    connect(manager, &Imap::AccountsManager::accountRemoved, this, [this](const QString &) { buildSectionList(); });
    connect(manager, &Imap::AccountsManager::displayNameChanged, this, [this](const QString &) { buildSectionList(); });

    buildSectionList();
    connect(m_sections, &QListWidget::currentRowChanged, this, [this](int) { sectionChanged(); });

    buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, Qt::Horizontal, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    layout->addWidget(buttons);

    EMIT_LATER_NOARG(this, reloadPasswordsRequested);
}

QSize SettingsDialog::sizeHint() const
{
    // QScrollArea's own size hint does not follow what is inside it, so the layout's
    // preferred size can be *smaller* than a page's content -- ImapPage was 16px
    // taller than the hint it reported, and so always opened with a scrollbar however
    // large the dialog was. Ask the pages what they actually contain instead.
    QSize content;
    for (auto *page : pages) {
        if (const auto *area = qobject_cast<const QScrollArea *>(page->asWidget())) {
            if (area->widget())
                content = content.expandedTo(area->widget()->sizeHint());
        } else {
            content = content.expandedTo(page->asWidget()->sizeHint());
        }
    }
    if (!content.isValid())
        return QDialog::sizeHint();

    // Room for the sidebar, the tab bar above an account's pages, the button box and
    // the frames around all of it, plus a little slack so the pages are not opened at
    // exactly their minimum.
    const QSize chrome(m_sections->minimumWidth() + 60, 120);
    // Two independent requirements: never smaller than a page's content (the bug), and
    // comfortably roomy rather than exactly minimal (the preference).
    return QDialog::sizeHint().expandedTo(content + chrome).expandedTo(QDialog::sizeHint() * 1.5);
}

void SettingsDialog::setOriginalPlugins(const QString &passwordPlugin, const QString &addressBookPlugin,
                                        const QString &spellcheckerPlugin)
{
    m_originalPasswordPlugin = passwordPlugin;
    m_originalAddressbookPlugin = addressBookPlugin;
    m_originalSpellcheckerPlugin = spellcheckerPlugin;
}

void SettingsDialog::adjustSizeToScrollAreas()
{
    QScrollArea *area = qobject_cast<QScrollArea*>(sender());
    if (!area || !area->widget()) {
        // Not every page is a scroll area wrapping a content widget -- AccountsPage
        // is a plain widget whose list scrolls itself -- and there is nothing to
        // align for those. This used to be a Q_ASSERT, which compiles away in a
        // release build and left a null dereference behind.
        return;
    }

    // task #A: figure the "minimum" size for the tabwidget

    // #A.1: search scrollareas and align their size to their content
    // update size of the widget in the tabbed scrollarea
    area->widget()->adjustSize();

    // figure the size demand of this scroll area (content + margins)
    const auto margins = area->contentsMargins();
    QSize minSize(area->widget()->size() + QSize(margins.left() + margins.right(), margins.top() + margins.bottom()));

    // TODO: clamp this to 640x480 or QDesktopWidget::availableGeometry() dependent?

    // do not shrink (prevent nasty size jumps for no reason)
    minSize.setWidth(qMax(area->width(), minSize.width()));
    minSize.setHeight(qMax(area->height(), minSize.height()));

    // task #B used to dig the QStackedWidget out of the QTabWidget to allow for the
    // tab bar's margins. The pages now live in a QStackedWidget directly, with the
    // sections beside it rather than above, so there is nothing to subtract.

    // task #C: convince the dialog to the new size
    // #C.1: arrest the page area
    m_pageStack->setMinimumSize(minSize);
    // #C.2: force a relayout of the dialog (do NOT use "adjustSize", which may still shrink)
    layout()->activate();
    // #C.3: release the page area minimum size
    m_pageStack->setMinimumSize(QSize(0, 0));
}

Plugins::PluginManager *SettingsDialog::pluginManager()
{
    return mainWindow->pluginManager();
}

Imap::ImapAccess *SettingsDialog::imapAccess()
{
    return mainWindow->imapAccess();
}

void SettingsDialog::accept()
{
    m_saveSignalCount = 0;

    Q_FOREACH(ConfigurationWidgetInterface *page, pages) {
        if (!page->checkValidity()) {
            showPage(page);
            return;
        }
        connect(page->asWidget(), SIGNAL(saved()), this, SLOT(slotAccept())); // new-signal-slot: we're abusing the type system a bit here, cannot use the new syntax
        ++m_saveSignalCount;
    }

#ifndef Q_OS_WIN
    // Try to wour around QSettings' inability to set umask for its file access. We don't want to set umask globally.
    QFile settingsFile(m_settings->fileName());
    settingsFile.setPermissions(QFile::ReadUser | QFile::WriteUser);
#endif

    buttons->setEnabled(false);
    Q_FOREACH(ConfigurationWidgetInterface *page, pages) {
        page->asWidget()->setEnabled(false);
    }

    Q_FOREACH(ConfigurationWidgetInterface *page, pages) {
        page->save(*m_settings);
    }

    m_settings->sync();
#ifndef Q_OS_WIN
    settingsFile.setPermissions(QFile::ReadUser | QFile::WriteUser);
#endif
}

void SettingsDialog::slotAccept()
{
    disconnect(sender(), SIGNAL(saved()), this, SLOT(slotAccept())); // new-signal-slot: we're abusing the type system a bit here, cannot use the new syntax
    if (--m_saveSignalCount > 0) {
        return;
    }

    QStringList passwordFailures;
    Q_FOREACH(ConfigurationWidgetInterface *page, pages) {
        QString message;
        if (page->passwordFailures(message)) {
            passwordFailures << message;
        }
    }
    if (!passwordFailures.isEmpty()) {
        Gui::Util::messageBoxWarning(this, tr("Saving passwords failed"),
                                     tr("<p>Couldn't save passwords. These were the error messages:</p>\n<p>%1</p>")
                                     .arg(passwordFailures.join(QStringLiteral("<br/>"))));
    }

    buttons->setEnabled(true);
    QDialog::accept();
}

void SettingsDialog::reject()
{
    // The changes were performed on the live data, so we have to make sure they are discarded when user cancels
#define HANDLE_PLUGIN(LOWERCASE, UPPERCASE) \
    if (!m_original##UPPERCASE##Plugin.isEmpty() && pluginManager()->LOWERCASE##Plugin() != m_original##UPPERCASE##Plugin) { \
        pluginManager()->set##UPPERCASE##Plugin(m_original##UPPERCASE##Plugin); \
    }
    HANDLE_PLUGIN(addressbook, Addressbook)
    HANDLE_PLUGIN(password, Password)
    HANDLE_PLUGIN(spellchecker, Spellchecker)
#undef HANDLE_PLUGIN
    // Identities are edited on the live models, so cancelling has to put every
    // account's back to what is on disk -- not just the one which happened to be shown
    mainWindow->reloadIdentitiesFromSettings();
    m_favoriteTags->loadFromSettings(*m_settings);
    QDialog::reject();
}

AccountTabs *SettingsDialog::accountTabsFor(const QString &accountId)
{
    if (auto *existing = m_accountPages.value(accountId))
        return existing;
    auto *account = mainWindow->accountsManager()->accountById(accountId);
    if (!account)
        return nullptr;

    auto *tabs = new AccountTabs(this, mainWindow, account);
    for (auto *page : tabs->pages())
        registerPage(page);
    m_pageStack->addWidget(tabs);
    m_accountPages.insert(accountId, tabs);
    return tabs;
}

void SettingsDialog::accountAboutToVanish(const QString &accountId)
{
    auto *tabs = m_accountPages.take(accountId);
    if (!tabs)
        return;

    // Nothing of this account's is saved on the way out -- it is being deleted, and
    // its AccountSettings, MSA::Account and password watcher go with it. Unregistering
    // first is what keeps the OK path from reaching into them afterwards.
    for (auto *page : tabs->pages())
        unregisterPage(page);
    m_pageStack->removeWidget(tabs);
    // Safe to destroy outright: removeAccount() defers the deletion out of the button's
    // own slot, so no code belonging to these pages is on the stack here
    delete tabs;
}

void SettingsDialog::registerPage(ConfigurationWidgetInterface *page)
{
    if (auto *area = qobject_cast<QScrollArea *>(page->asWidget())) {

        // A QScrollArea's size hint ignores what is inside it, so a page whose content
        // is taller than that hint opens with a scrollbar however big the dialog is --
        // ImapPage did exactly that. AdjustToContents makes the hint follow the
        // content, which is what adjustSizeToScrollAreas() was compensating for.
        area->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
    }
    connect(page->asWidget(), SIGNAL(widgetsUpdated()), SLOT(adjustSizeToScrollAreas())); // new-signal-slot: we're abusing the type system a bit here, cannot use the new syntax
    QMetaObject::invokeMethod(page->asWidget(), "updateWidgets", Qt::QueuedConnection);
    pages << page;
}

void SettingsDialog::showPage(ConfigurationWidgetInterface *page)
{
    auto *widget = page->asWidget();
    // An account's pages are tabs inside its entry in the stack, not entries of their
    // own, so showing one means selecting its account in the sidebar, that account's
    // entry in the stack, and the tab within it. Handing the tab straight to
    // setCurrentWidget() does nothing at all -- it is not a child of the stack.
    for (auto it = m_accountPages.constBegin(); it != m_accountPages.constEnd(); ++it) {
        auto *tabs = it.value();
        const int tabIndex = tabs->indexOf(widget);
        if (tabIndex < 0)
            continue;
        for (int row = 0; row < m_sections->count(); ++row) {
            if (m_sections->item(row)->data(Qt::UserRole + 1).toString() == it.key()) {
                m_sections->setCurrentRow(row);
                break;
            }
        }
        m_pageStack->setCurrentWidget(tabs);
        tabs->setCurrentIndex(tabIndex);
        return;
    }

    // An application-wide page: its own entry in the stack, and its own sidebar row
    const int index = m_pageStack->indexOf(widget);
    if (index < 0)
        return;
    for (int row = 0; row < m_sections->count(); ++row) {
        auto *item = m_sections->item(row);
        if (item->data(Qt::UserRole + 1).toString().isEmpty()
                && item->data(Qt::UserRole).toInt() == index) {
            m_sections->setCurrentRow(row);
            break;
        }
    }
    m_pageStack->setCurrentIndex(index);
}

void SettingsDialog::unregisterPage(ConfigurationWidgetInterface *page)
{
    // Including the queued updateWidgets() which registerPage() posted, if it has not
    // been delivered yet: it would run against a page whose account is already gone
    page->asWidget()->disconnect(this);
    disconnect(page->asWidget(), nullptr, this, nullptr);
    pages.removeAll(page);
}

int SettingsDialog::addPage(ConfigurationWidgetInterface *page)
{
    registerPage(page);
    return m_pageStack->addWidget(page->asWidget());
}

/** @short Rebuild the sidebar from the current set of accounts */
void SettingsDialog::buildSectionList(const QString &selectAccountId)
{
    if (m_rebuildingSections)
        return;
    m_rebuildingSections = true;
    // Anything below can re-point the pages, which can emit signals asking for another
    // rebuild; let this one finish rather than nesting
    struct Guard {
        bool &flag;
        ~Guard() { flag = false; }
    } guard{m_rebuildingSections};

    // Remember where the user was, so renaming an account does not move them; adding
    // one passes the new account explicitly instead.
    const QString wantedAccount = selectAccountId.isEmpty() ? selectedSidebarAccount() : selectAccountId;
    const int wantedPage = m_pageStack->currentIndex();

    QSignalBlocker blocker(m_sections);
    m_sections->clear();

    auto addSection = [this](const QString &title, int pageIndex, const QString &accountId) {
        auto *item = new QListWidgetItem(title, m_sections);
        item->setData(Qt::UserRole, pageIndex);
        item->setData(Qt::UserRole + 1, accountId);
        return item;
    };

    addSection(tr("General"), m_generalIndex, QString());
    addSection(tr("Favorite tags"), m_favoriteTagsIndex, QString());

    // A rule rather than a parent item: the sidebar is one level deep, so the accounts
    // are simply the entries below the line
    auto *rule = new QListWidgetItem(m_sections);
    rule->setFlags(Qt::NoItemFlags);
    rule->setData(SidebarDelegate::SeparatorRole, true);
    rule->setSizeHint(QSize(0, 9));

    QListWidgetItem *toSelect = nullptr;
    for (const auto &accountId : mainWindow->accountsManager()->accountIds()) {
        // An account's page index is not known until its tabs exist, which is why the
        // row carries its id and sectionChanged() resolves the widget
        auto *item = addSection(mainWindow->accountsManager()->displayName(accountId),
                                -1, accountId);
        if (accountId == wantedAccount)
            toSelect = item;
    }

    if (!toSelect) {
        for (int i = 0; i < m_sections->count(); ++i) {
            auto *item = m_sections->item(i);
            if (item->flags() != Qt::NoItemFlags
                    && item->data(Qt::UserRole + 1).toString().isEmpty()
                    && item->data(Qt::UserRole).toInt() == wantedPage) {
                toSelect = item;
                break;
            }
        }
    }
    blocker.unblock();
    m_sections->setCurrentItem(toSelect ? toSelect : m_sections->item(0));
    sectionChanged();
}

QString SettingsDialog::selectedSidebarAccount() const
{
    auto *item = m_sections->currentItem();
    return item ? item->data(Qt::UserRole + 1).toString() : QString();
}

void SettingsDialog::sectionChanged()
{
    auto *item = m_sections->currentItem();
    if (!item || item->flags() == Qt::NoItemFlags)
        return;

    const QString accountId = item->data(Qt::UserRole + 1).toString();
    if (accountId.isEmpty()) {
        m_pageStack->setCurrentIndex(item->data(Qt::UserRole).toInt());
        return;
    }
    // An account's tabs are built the first time its row is selected, and live exactly
    // as long as the account does
    if (auto *tabs = accountTabsFor(accountId))
        m_pageStack->setCurrentWidget(tabs);
}

void SettingsDialog::addAccountClicked()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Add Account"), tr("Account name:"),
                                               QLineEdit::Normal, QString(), &ok);
    if (!ok)
        return;
    auto *account = mainWindow->accountsManager()->addAccount(name.trimmed());
    buildSectionList(account->settings()->accountId());
}

void SettingsDialog::removeAccount(const QString &accountId)
{
    if (accountId.isEmpty())
        return;
    auto *manager = mainWindow->accountsManager();
    const bool isLast = manager->accountCount() < 2;

    // Everything this drops is gone for good, so say so rather than just asking
    const QString question = isLast
            ? tr("<p>Really remove the account <b>%1</b>?</p>"
                 "<p>Its settings, its offline cache and its stored passwords will be "
                 "deleted. Mail on the server is not touched.</p>"
                 "<p>This is the only account, so Trojit&aacute; will be left with none "
                 "until you add one.</p>")
            : tr("<p>Really remove the account <b>%1</b>?</p>"
                 "<p>Its settings, its offline cache and its stored passwords "
                 "will be deleted. Mail on the server is not touched.</p>");
    if (QMessageBox::question(this, tr("Remove Account"),
                              question.arg(manager->displayName(accountId).toHtmlEscaped()),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    // Out of this call: removing the account destroys the very page whose Delete
    // button is running this, and returning into a freed widget is how deleting an
    // account used to crash. Everything downstream -- accountAboutToVanish() here,
    // MainWindow::forgetAccount() -- then runs with nothing of the account's on the
    // stack. AccountsManager::accountRemoved is already wired to buildSectionList().
    QTimer::singleShot(0, this, [this, accountId]() {
        mainWindow->accountsManager()->removeAccount(accountId);
    });
}

AccountTabs::AccountTabs(SettingsDialog *parent, MainWindow *mainWindow, Imap::ImapAccess *account)
    : QTabWidget(parent), m_accountId(account->settings()->accountId())
{
    Q_ASSERT(account);
    auto *accountPage = new AccountPage(parent, mainWindow, account);
    auto *imapPage = new ImapPage(parent, account);
    auto *outgoingPage = new OutgoingPage(parent, account);
    auto *cachePage = new CachePage(parent, account);
    auto *identitiesPage = new IdentitiesPage(parent, mainWindow, account);

    addTab(accountPage, tr("&Account"));
    addTab(imapPage, tr("I&MAP"));
    addTab(outgoingPage, tr("&SMTP"));
    addTab(cachePage, tr("&Offline"));
    addTab(identitiesPage, tr("I&dentities"));

    m_pages << accountPage << imapPage << outgoingPage << cachePage << identitiesPage;
}


AccountPage::AccountPage(SettingsDialog *parent, MainWindow *mainWindow, Imap::ImapAccess *account)
    : QWidget(parent), m_parent(parent), m_mainWindow(mainWindow)
    , m_accountId(account->settings()->accountId())
{
    Q_ASSERT(account);
    auto *layout = new QVBoxLayout(this);

    auto *form = new QFormLayout();
    m_name = new QLineEdit(this);
    form->addRow(tr("Account name:"), m_name);
    m_serverSummary = new QLabel(this);
    m_serverSummary->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(tr("Server:"), m_serverSummary);
    layout->addLayout(form);

    layout->addStretch();

    auto *buttonRow = new QHBoxLayout();
    m_remove = new QPushButton(tr("Delete Account..."), this);
    buttonRow->addWidget(m_remove);
    buttonRow->addStretch();
    layout->addLayout(buttonRow);

    // The name is applied as soon as the user leaves the field, so the sidebar and the
    // From dropdown agree with what is on screen without waiting for Save
    connect(m_name, &QLineEdit::editingFinished, this, &AccountPage::nameEdited);
    connect(m_remove, &QAbstractButton::clicked, this, &AccountPage::removeClicked);

    // Filling the field in is not the user editing it
    {
        QSignalBlocker blocker(m_name);
        m_name->setText(m_mainWindow->accountsManager()->displayName(m_accountId));
    }

    const QString user = account->username();
    const QString server = account->server();
    m_serverSummary->setText(server.isEmpty()
                             ? tr("not configured yet")
                             : (user.isEmpty() ? server : user + QLatin1Char('@') + server));
    m_remove->setToolTip(tr("Delete this account, its offline cache and its stored passwords"));
}

void AccountPage::updateWidgets()
{
    emit widgetsUpdated();
}

void AccountPage::nameEdited()
{
    auto *manager = m_mainWindow->accountsManager();
    const QString wanted = m_name->text().trimmed();
    if (wanted.isEmpty() || wanted == manager->displayName(m_accountId))
        return;
    // setDisplayName emits displayNameChanged, which the dialog already listens to
    manager->setDisplayName(m_accountId, wanted);
}

void AccountPage::removeClicked()
{
    m_parent->removeAccount(m_accountId);
}

void AccountPage::save(QSettings &s)
{
    // The name is applied as it is edited; nothing here is deferred
    Q_UNUSED(s);
    emit saved();
}

QWidget *AccountPage::asWidget()
{
    return this;
}

bool AccountPage::checkValidity() const
{
    return true;
}

bool AccountPage::passwordFailures(QString &message) const
{
    Q_UNUSED(message);
    return false;
}

IdentitiesPage::IdentitiesPage(SettingsDialog *parent, MainWindow *mainWindow, Imap::ImapAccess *account)
    : QWidget(parent), m_parent(parent), m_mainWindow(mainWindow)
    , m_accountSettings(account->settings())
    , m_identitiesModel(mainWindow->senderIdentitiesModel(account->settings()->accountId()))
{
    Q_ASSERT(account);
    // MainWindow gives every account an identities model as it is created, so an
    // account which exists always has one to edit
    Q_ASSERT(m_identitiesModel);
    auto *layout = new QVBoxLayout(this);

    m_view = new QTableView(this);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setGridStyle(Qt::NoPen);
    m_view->horizontalHeader()->setStretchLastSection(true);
    layout->addWidget(m_view, 1);

    auto *buttonRow = new QHBoxLayout();
    m_addButton = new QPushButton(tr("Add..."), this);
    m_editButton = new QPushButton(tr("Edit..."), this);
    m_deleteButton = new QPushButton(tr("Delete"), this);
    m_upButton = new QPushButton(UiUtils::loadIcon(QStringLiteral("go-up")), QString(), this);
    m_downButton = new QPushButton(UiUtils::loadIcon(QStringLiteral("go-down")), QString(), this);
    for (auto *b : {m_addButton, m_editButton, m_deleteButton, m_upButton, m_downButton})
        buttonRow->addWidget(b);
    buttonRow->addStretch();
    layout->addLayout(buttonRow);

    connect(m_addButton, &QAbstractButton::clicked, this, &IdentitiesPage::addButtonClicked);
    connect(m_editButton, &QAbstractButton::clicked, this, &IdentitiesPage::editButtonClicked);
    connect(m_deleteButton, &QAbstractButton::clicked, this, &IdentitiesPage::deleteButtonClicked);
    connect(m_upButton, &QAbstractButton::clicked, this, [this]() { moveIdentityBy(-1); });
    connect(m_downButton, &QAbstractButton::clicked, this, [this]() { moveIdentityBy(1); });
    connect(m_view, &QAbstractItemView::clicked, this, &IdentitiesPage::updateWidgets);
    connect(m_view, &QAbstractItemView::doubleClicked, this, &IdentitiesPage::editButtonClicked);

    m_view->setModel(m_identitiesModel);
    m_view->hideColumn(Composer::SenderIdentitiesModel::COLUMN_ORGANIZATION);
    m_view->setColumnHidden(Composer::SenderIdentitiesModel::COLUMN_SIGNATURE, true);
    m_view->resizeColumnToContents(Composer::SenderIdentitiesModel::COLUMN_NAME);
    m_view->resizeRowsToContents();
    updateWidgets();
}

void IdentitiesPage::updateWidgets()
{
    const bool valid = m_view->currentIndex().isValid();
    m_editButton->setEnabled(valid);
    m_deleteButton->setEnabled(valid);
    m_upButton->setEnabled(valid && m_view->currentIndex().row() > 0);
    m_downButton->setEnabled(valid && m_view->currentIndex().row() < m_identitiesModel->rowCount() - 1);
    m_view->resizeColumnToContents(Composer::SenderIdentitiesModel::COLUMN_NAME);
    emit widgetsUpdated();
}

void IdentitiesPage::moveIdentityBy(const int offset)
{
    const int from = m_view->currentIndex().row();
    const int to = from + offset;
    if (from < 0 || to < 0 || to >= m_identitiesModel->rowCount())
        return;
    m_identitiesModel->moveIdentity(from, to);
    updateWidgets();
}

void IdentitiesPage::addButtonClicked()
{
    m_identitiesModel->appendIdentity(Composer::ItemSenderIdentity());
    m_view->setCurrentIndex(m_identitiesModel->index(m_identitiesModel->rowCount() - 1, 0));
    auto *dialog = new EditIdentity(this, m_identitiesModel, m_view->currentIndex());
    dialog->setDeleteOnReject();
    dialog->setWindowTitle(tr("Add Identity"));
    dialog->setModal(true);
    dialog->show();
    updateWidgets();
}

void IdentitiesPage::editButtonClicked()
{
    if (!m_view->currentIndex().isValid())
        return;
    auto *dialog = new EditIdentity(this, m_identitiesModel, m_view->currentIndex());
    dialog->setDeleteOnReject(false);
    dialog->setWindowTitle(tr("Edit Identity"));
    dialog->setModal(true);
    dialog->show();
    updateWidgets();
}

void IdentitiesPage::deleteButtonClicked()
{
    if (!m_view->currentIndex().isValid())
        return;
    const int row = m_view->currentIndex().row();
    if (QMessageBox::question(this, tr("Delete Identity?"),
                              tr("Are you sure you want to delete identity %1 <%2>?")
                              .arg(m_identitiesModel->index(row, Composer::SenderIdentitiesModel::COLUMN_NAME).data().toString(),
                                   m_identitiesModel->index(row, Composer::SenderIdentitiesModel::COLUMN_EMAIL).data().toString()),
                              QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
        m_identitiesModel->removeIdentityAt(row);
        updateWidgets();
    }
}

void IdentitiesPage::save(QSettings &s)
{
    // Into the owning account's group
    m_identitiesModel->saveToSettings(s, Common::AccountSettings::groupFor(
                                          m_accountSettings->accountId()) + QLatin1Char('/'));
    emit saved();
}

QWidget *IdentitiesPage::asWidget()
{
    return this;
}

bool IdentitiesPage::checkValidity() const
{
    if (m_identitiesModel->rowCount() < 1) {
        // Used to live on GeneralPage, back when there was one set of identities for
        // the whole application. An account cannot send mail without one.
        QToolTip::showText(m_view->mapToGlobal(QPoint(10, m_view->height() / 2)),
                           tr("Please define some identities here"), nullptr);
        return false;
    }
    return true;
}

bool IdentitiesPage::passwordFailures(QString &message) const
{
    Q_UNUSED(message);
    return false;
}

FavoriteTagsPage::FavoriteTagsPage(SettingsDialog *parent, QSettings &s, Imap::Mailbox::FavoriteTagsModel *favoriteTagsModel):
    QScrollArea(parent), Ui_FavoriteTagsPage(), m_favoriteTagsModel(favoriteTagsModel), m_parent(parent)
{
    Ui_FavoriteTagsPage::setupUi(this);
    Q_ASSERT(m_favoriteTagsModel);
    moveUpButton->setIcon(UiUtils::loadIcon(QStringLiteral("go-up")));
    moveDownButton->setIcon(UiUtils::loadIcon(QStringLiteral("go-down")));
    tagTableView->setModel(m_favoriteTagsModel);
    tagTableView->setItemDelegate(new ColoredItemDelegate(this));
    tagTableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    tagTableView->setSelectionMode(QAbstractItemView::SingleSelection);
    tagTableView->setGridStyle(Qt::NoPen);
    tagTableView->resizeRowsToContents();
    tagTableView->horizontalHeader()->setStretchLastSection(true);
    // show tag name in color instead
    tagTableView->hideColumn(Imap::Mailbox::FavoriteTagsModel::COLUMN_COLOR);

    connect(tagTableView, &QAbstractItemView::clicked, this, &FavoriteTagsPage::updateWidgets);
    connect(tagTableView, &QAbstractItemView::doubleClicked, this, &FavoriteTagsPage::editButtonClicked);
    connect(m_favoriteTagsModel, &QAbstractItemModel::modelReset, this, &FavoriteTagsPage::updateWidgets);
    connect(m_favoriteTagsModel, &QAbstractItemModel::rowsInserted, this, &FavoriteTagsPage::updateWidgets);
    connect(m_favoriteTagsModel, &QAbstractItemModel::rowsRemoved, this, &FavoriteTagsPage::updateWidgets);
    connect(m_favoriteTagsModel, &QAbstractItemModel::dataChanged, this, &FavoriteTagsPage::updateWidgets);
    connect(moveUpButton, &QAbstractButton::clicked, this, [this](){ FavoriteTagsPage::moveTagBy(-1); });
    connect(moveDownButton, &QAbstractButton::clicked, this, [this](){ FavoriteTagsPage::moveTagBy(1); });
    connect(addButton, &QAbstractButton::clicked, this, &FavoriteTagsPage::addButtonClicked);
    connect(editButton, &QAbstractButton::clicked, this, &FavoriteTagsPage::editButtonClicked);
    connect(deleteButton, &QAbstractButton::clicked, this, &FavoriteTagsPage::deleteButtonClicked);

    updateWidgets();
}

void FavoriteTagsPage::updateWidgets()
{
    bool enabled = tagTableView->currentIndex().isValid();
    deleteButton->setEnabled(enabled);
    editButton->setEnabled(enabled);
    bool upEnabled = m_favoriteTagsModel->rowCount() > 0 && tagTableView->currentIndex().row() > 0;
    bool downEnabled = m_favoriteTagsModel->rowCount() > 0 && tagTableView->currentIndex().isValid() &&
            tagTableView->currentIndex().row() < m_favoriteTagsModel->rowCount() - 1;
    moveUpButton->setEnabled(upEnabled);
    moveDownButton->setEnabled(downEnabled);

    tagTableView->resizeColumnToContents(Imap::Mailbox::FavoriteTagsModel::COLUMN_INDEX);
    tagTableView->resizeColumnToContents(Imap::Mailbox::FavoriteTagsModel::COLUMN_NAME);

    emit widgetsUpdated();
}

void FavoriteTagsPage::moveTagBy(const int offset)
{
    int from = tagTableView->currentIndex().row();
    int to = tagTableView->currentIndex().row() + offset;

    m_favoriteTagsModel->moveTag(from, to);
    updateWidgets();
}

void FavoriteTagsPage::addButtonClicked()
{
    m_favoriteTagsModel->appendTag(Imap::Mailbox::ItemFavoriteTagItem());
    tagTableView->setCurrentIndex(m_favoriteTagsModel->index(m_favoriteTagsModel->rowCount() - 1, 0));
    EditFavoriteTag *dialog = new EditFavoriteTag(this, m_favoriteTagsModel, tagTableView->currentIndex());
    dialog->setDeleteOnReject();
    dialog->setWindowTitle(tr("Add New Tag"));
    dialog->show();
    updateWidgets();
}

void FavoriteTagsPage::editButtonClicked()
{
    EditFavoriteTag *dialog = new EditFavoriteTag(this, m_favoriteTagsModel, tagTableView->currentIndex());
    dialog->setWindowTitle(tr("Edit Tag"));
    dialog->show();
}

void FavoriteTagsPage::deleteButtonClicked()
{
    Q_ASSERT(tagTableView->currentIndex().isValid());
    m_favoriteTagsModel->removeTagAt(tagTableView->currentIndex().row());
    updateWidgets();
}

void FavoriteTagsPage::save(QSettings &s)
{
    m_favoriteTagsModel->saveToSettings(s);

    emit saved();
}

QWidget *FavoriteTagsPage::asWidget()
{
    return this;
}

bool FavoriteTagsPage::checkValidity() const
{
    return true;
}

bool FavoriteTagsPage::passwordFailures(QString &message) const
{
    Q_UNUSED(message);
    return false;
}

GeneralPage::GeneralPage(SettingsDialog *parent, QSettings &s):
    QScrollArea(parent), Ui_GeneralPage(), m_parent(parent)
{
    Ui_GeneralPage::setupUi(this);

    Plugins::PluginManager *pluginManager = parent->pluginManager();
    QMap<QString, QString>::const_iterator it;
    int i;

#define HANDLE_PLUGIN(LOWERCASE, UPPERCASE, DISABLE, NOTFOUND) \
    const QMap<QString, QString> &LOWERCASE##Plugins = pluginManager->available##UPPERCASE##Plugins(); \
    const QString &LOWERCASE##Plugin = pluginManager->LOWERCASE##Plugin(); \
    int LOWERCASE##Index = -1; \
    \
    for (it = LOWERCASE##Plugins.constBegin(), i = 0; it != LOWERCASE##Plugins.constEnd(); ++it, ++i) { \
        LOWERCASE##Box->addItem(it.value(), it.key()); \
        if (LOWERCASE##Index < 0 && LOWERCASE##Plugin == it.key()) \
            LOWERCASE##Index = i; \
    } \
    \
    LOWERCASE##Box->addItem(DISABLE); \
    \
    if (LOWERCASE##Plugin == QLatin1String("none")) \
        LOWERCASE##Index = LOWERCASE##Box->count()-1; \
    \
    if (LOWERCASE##Index == -1) { \
        if (!LOWERCASE##Plugin.isEmpty()) \
            LOWERCASE##Box->addItem(NOTFOUND.arg(LOWERCASE##Plugin), LOWERCASE##Plugin); \
        LOWERCASE##Index = LOWERCASE##Box->count()-1; \
    } \
    \
    LOWERCASE##Box->setCurrentIndex(LOWERCASE##Index);

    QString pluginNotFound = tr("Plugin not found (%1)");
    HANDLE_PLUGIN(addressbook, Addressbook, tr("Disable address book"), pluginNotFound)
    HANDLE_PLUGIN(password, Password, tr("Disable passwords"), pluginNotFound)
    HANDLE_PLUGIN(spellchecker, Spellchecker, tr("Disable spell checking"), pluginNotFound)
#undef HANDLE_PLUGIN

    m_parent->setOriginalPlugins(passwordPlugin, addressbookPlugin, spellcheckerPlugin);


    markReadCheckbox->setChecked(s.value(Common::SettingsNames::autoMarkReadEnabled, QVariant(true)).toBool());
    markReadSeconds->setValue(s.value(Common::SettingsNames::autoMarkReadSeconds, QVariant(0)).toUInt());
    connect(markReadCheckbox, &QAbstractButton::toggled, markReadSeconds, &QWidget::setEnabled);

    auto mboxDropAction = s.value(Common::SettingsNames::mboxDropAction, QVariant(QStringLiteral("ask"))).toString();

    connect(mboxDropActionCheckbox, &QAbstractButton::toggled, mboxDropActionBox, &QWidget::setEnabled);
    if (mboxDropAction != QStringLiteral("ask"))
        mboxDropActionCheckbox->setChecked(true);

    mboxDropActionBox->addItem(tr("Move"), QStringLiteral("move"));
    if (mboxDropAction == QStringLiteral("move"))
        mboxDropActionBox->setCurrentIndex(mboxDropActionBox->count() - 1);
    mboxDropActionBox->addItem(tr("Copy"), QStringLiteral("copy"));
    if (mboxDropAction == QStringLiteral("copy"))
        mboxDropActionBox->setCurrentIndex(mboxDropActionBox->count() - 1);

    guiSystrayCheckbox->setChecked(s.value(Common::SettingsNames::guiShowSystray, QVariant(true)).toBool());
    guiStartMinimizedCheckbox->setChecked(s.value(Common::SettingsNames::guiStartMinimized, QVariant(false)).toBool());

    preferPlaintextCheckbox->setChecked(s.value(Common::SettingsNames::guiPreferPlaintextRendering).toBool());

    connect(passwordBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &GeneralPage::passwordPluginChanged);

    connect(this, &GeneralPage::reloadPasswords, m_parent, &SettingsDialog::reloadPasswordsRequested);

    updateWidgets();
}

void GeneralPage::passwordPluginChanged()
{
    const QString &passwordPlugin = m_parent->pluginManager()->passwordPlugin();
    const QString &selectedPasswordPlugin = passwordBox->itemData(passwordBox->currentIndex()).toString();

    if (selectedPasswordPlugin != passwordPlugin) {
        m_parent->pluginManager()->setPasswordPlugin(selectedPasswordPlugin);
        emit reloadPasswords();
    }
}

void GeneralPage::updateWidgets()
{
    // Nothing on this page depends on anything else on it; the identities moved to
    // IdentitiesPage, under the account which owns them.
    emit widgetsUpdated();
}

void GeneralPage::save(QSettings &s)
{
    s.setValue(Common::SettingsNames::autoMarkReadEnabled, markReadCheckbox->isChecked());
    s.setValue(Common::SettingsNames::autoMarkReadSeconds, markReadSeconds->value());
    s.setValue(Common::SettingsNames::mboxDropAction,
            mboxDropActionCheckbox->isChecked() ? mboxDropActionBox->currentData() : QStringLiteral("ask"));
    s.setValue(Common::SettingsNames::guiPreferPlaintextRendering, preferPlaintextCheckbox->isChecked());
    s.setValue(Common::SettingsNames::guiShowSystray, guiSystrayCheckbox->isChecked());
    s.setValue(Common::SettingsNames::guiStartMinimized, guiStartMinimizedCheckbox->isChecked());

#define HANDLE_PLUGIN(LOWERCASE, UPPERCASE) \
    const QString &LOWERCASE##Plugin = m_parent->pluginManager()->LOWERCASE##Plugin(); \
    const QString &selected##UPPERCASE##Plugin = LOWERCASE##Box->itemData(LOWERCASE##Box->currentIndex()).toString(); \
    if (selected##UPPERCASE##Plugin != LOWERCASE##Plugin) { \
        m_parent->pluginManager()->set##UPPERCASE##Plugin(selected##UPPERCASE##Plugin); \
    }

    HANDLE_PLUGIN(addressbook, Addressbook);
    HANDLE_PLUGIN(password, Password);
    HANDLE_PLUGIN(spellchecker, Spellchecker);
#undef HANDLE_PLUGIN

    emit saved();
}

QWidget *GeneralPage::asWidget()
{
    return this;
}

bool GeneralPage::checkValidity() const
{
    return true;
}

bool GeneralPage::passwordFailures(QString &message) const
{
    Q_UNUSED(message);
    return false;
}

EditIdentity::EditIdentity(QWidget *parent, Composer::SenderIdentitiesModel *identitiesModel, const QModelIndex &currentIndex):
    QDialog(parent), Ui_EditIdentity(), m_identitiesModel(identitiesModel), m_deleteOnReject(false)
{
    Ui_EditIdentity::setupUi(this);
    m_mapper = new QDataWidgetMapper(this);
    m_mapper->setModel(m_identitiesModel);
    m_mapper->addMapping(realNameLineEdit, Composer::SenderIdentitiesModel::COLUMN_NAME);
    m_mapper->addMapping(emailLineEdit, Composer::SenderIdentitiesModel::COLUMN_EMAIL);
    m_mapper->addMapping(organisationLineEdit, Composer::SenderIdentitiesModel::COLUMN_ORGANIZATION);
    m_mapper->addMapping(signaturePlainTextEdit, Composer::SenderIdentitiesModel::COLUMN_SIGNATURE);
    m_mapper->setSubmitPolicy(QDataWidgetMapper::ManualSubmit);
    m_mapper->setCurrentIndex(currentIndex.row());
    buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);
    connect(realNameLineEdit, &QLineEdit::textChanged, this, &EditIdentity::enableButton);
    connect(emailLineEdit, &QLineEdit::textChanged, this, &EditIdentity::enableButton);
    connect(organisationLineEdit, &QLineEdit::textChanged, this, &EditIdentity::enableButton);
    connect(signaturePlainTextEdit, &QPlainTextEdit::textChanged, this, &EditIdentity::enableButton);
    connect(buttonBox->button(QDialogButtonBox::Ok), &QAbstractButton::clicked, this, &QDialog::accept);
    connect(buttonBox->button(QDialogButtonBox::Cancel), &QAbstractButton::clicked, this, &QDialog::reject);
    connect(this, &QDialog::accepted, m_mapper, &QDataWidgetMapper::submit);
    connect(this, &QDialog::rejected, this, &EditIdentity::onReject);
    setModal(true);
    signaturePlainTextEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
}

void EditIdentity::enableButton()
{
    buttonBox->button(QDialogButtonBox::Ok)->setEnabled(
        !realNameLineEdit->text().isEmpty() && !emailLineEdit->text().isEmpty());
}

/** @short If enabled, make sure that the current row gets deleted when the dialog is rejected */
void EditIdentity::setDeleteOnReject(const bool reject)
{
    m_deleteOnReject = reject;
}

void EditIdentity::onReject()
{
    if (m_deleteOnReject)
        m_identitiesModel->removeIdentityAt(m_mapper->currentIndex());
}

EditFavoriteTag::EditFavoriteTag(QWidget *parent, Imap::Mailbox::FavoriteTagsModel *favoriteTagsModel, const QModelIndex &currentIndex):
    QDialog(parent), Ui_EditFavoriteTag(), m_favoriteTagsModel(favoriteTagsModel), currentIndex(currentIndex), m_deleteOnReject(false)
{
    Ui_EditFavoriteTag::setupUi(this);

    nameLineEdit->setText(name());
    setColorButtonColor(color());
    buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);

    connect(colorButton, &QAbstractButton::clicked, this, &EditFavoriteTag::colorButtonClick);
    connect(nameLineEdit, &QLineEdit::textChanged, this, &EditFavoriteTag::tryEnableButton);

    connect(buttonBox->button(QDialogButtonBox::Ok), &QAbstractButton::clicked, this, &QDialog::accept);
    connect(buttonBox->button(QDialogButtonBox::Cancel), &QAbstractButton::clicked, this, &QDialog::reject);
    connect(this, &QDialog::accepted, this, &EditFavoriteTag::onAccept);
    connect(this, &QDialog::rejected, this, &EditFavoriteTag::onReject);
    setModal(true);
}

QString EditFavoriteTag::name()
{
    return m_favoriteTagsModel->data(m_favoriteTagsModel->index(currentIndex.row(), Imap::Mailbox::FavoriteTagsModel::COLUMN_NAME)).toString();
}

QString EditFavoriteTag::color()
{
    return m_favoriteTagsModel->data(m_favoriteTagsModel->index(currentIndex.row(), Imap::Mailbox::FavoriteTagsModel::COLUMN_COLOR)).toString();
}

void EditFavoriteTag::setColorButtonColor(const QString color)
{
    colorButton->setProperty("colorName", color);
    QPalette pal = colorButton->palette();
    pal.setColor(QPalette::Button, QColor(color));
    colorButton->setAutoFillBackground(true);
    colorButton->setPalette(pal);
    colorButton->setFlat(true);
    colorButton->update();
}

void EditFavoriteTag::colorButtonClick()
{
    const QColor color = QColorDialog::getColor(QColor(colorButton->property("colorName").toString()), this, tr("Select tag color"));
    if (color.isValid()) {
        setColorButtonColor(color.name());
        tryEnableButton();
    }
}

void EditFavoriteTag::tryEnableButton()
{
    buttonBox->button(QDialogButtonBox::Ok)->setEnabled(
        !nameLineEdit->text().isEmpty() && QColor(colorButton->property("colorName").toString()).isValid()
    );
}

/** @short If enabled, make sure that the current row gets deleted when the dialog is rejected */
void EditFavoriteTag::setDeleteOnReject(const bool reject)
{
    m_deleteOnReject = reject;
}

void EditFavoriteTag::onAccept()
{
    m_favoriteTagsModel->setData(m_favoriteTagsModel->index(currentIndex.row(), Imap::Mailbox::FavoriteTagsModel::COLUMN_NAME),
            nameLineEdit->text());
    m_favoriteTagsModel->setData(m_favoriteTagsModel->index(currentIndex.row(), Imap::Mailbox::FavoriteTagsModel::COLUMN_COLOR),
            colorButton->property("colorName"));
}

void EditFavoriteTag::onReject()
{
    if (m_deleteOnReject)
        m_favoriteTagsModel->removeTagAt(currentIndex.row());
}

ImapPage::ImapPage(SettingsDialog *parent, Imap::ImapAccess *account): QScrollArea(parent), Ui_ImapPage(), m_parent(parent),
    m_account(account), m_accountSettings(account->settings()), m_pwWatcher(account->passwordWatcher())
{
    Q_ASSERT(account);
    Ui_ImapPage::setupUi(this);
    method->insertItem(NETWORK, tr("Network Connection"));
    method->insertItem(PROCESS, tr("Local Process"));

    encryption->insertItem(NONE, tr("No encryption"));
    encryption->insertItem(STARTTLS, tr("Use encryption (STARTTLS)"));
    encryption->insertItem(SSL, tr("Force encryption (TLS)"));
    portWarning->setStyleSheet(SettingsDialog::warningStyleSheet);
    imapPort->setValidator(new QIntValidator(1, 65535, this));

    // Wired once: these follow the widgets, not the account
    connect(imapPort, &QLineEdit::textChanged, this, &ImapPage::maybeShowPortWarning);
    connect(encryption, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &ImapPage::maybeShowPortWarning);
    connect(method, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &ImapPage::maybeShowPortWarning);
    connect(encryption, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &ImapPage::changePort);
    connect(imapPass, &QLineEdit::textChanged, this, &ImapPage::updateWidgets);
    connect(method, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &ImapPage::updateWidgets);

    // The password watcher belongs to the account, and so does this page, so these
    // hold for as long as either exists
    connect(m_pwWatcher, &UiUtils::PasswordWatcher::stateChanged, this, &ImapPage::updateWidgets);
    connect(m_pwWatcher, &UiUtils::PasswordWatcher::savingFailed, this, [this]() { emit saved(); });
    connect(m_pwWatcher, &UiUtils::PasswordWatcher::savingDone, this, [this]() { emit saved(); });
    connect(m_pwWatcher, &UiUtils::PasswordWatcher::readingDone, this, &ImapPage::slotSetPassword);
    connect(m_parent, &SettingsDialog::reloadPasswordsRequested, this, [this]() {
        imapPass->clear();
        m_pwWatcher->reloadPassword();
    });

    loadFromAccount();
    updateWidgets();
    maybeShowPortWarning();
}

/** @short Fill the widgets from the account this page belongs to */
void ImapPage::loadFromAccount()
{
    auto &s = *m_accountSettings;
    using Common::SettingsNames;
    int defaultImapPort = Common::PORT_IMAPS;

    if (s.value(SettingsNames::imapMethodKey).toString() == SettingsNames::methodTCP) {
        method->setCurrentIndex(NETWORK);

        if (s.value(SettingsNames::imapStartTlsKey,true).toBool())
            encryption->setCurrentIndex(STARTTLS);
        else
            encryption->setCurrentIndex(NONE);

        defaultImapPort = Common::PORT_IMAP;
    } else if (s.value(SettingsNames::imapMethodKey).toString() == SettingsNames::methodSSL) {
        method->setCurrentIndex(NETWORK);
        encryption->setCurrentIndex(SSL);
    } else if (s.value(SettingsNames::imapMethodKey).toString() == SettingsNames::methodProcess) {
        method->setCurrentIndex(PROCESS);
    } else {
        // Default settings -- let's assume SSL and hope that users who just press Cancel will configure when they see
        // the network error...
        method->setCurrentIndex(NETWORK);
        encryption->setCurrentIndex(SSL);
    }

    imapHost->setText(s.value(SettingsNames::imapHostKey).toString());
    imapPort->setText(s.value(SettingsNames::imapPortKey, QString::number(defaultImapPort)).toString());
    imapUser->setText(s.value(SettingsNames::imapUserKey).toString());
    processPath->setText(s.value(SettingsNames::imapProcessKey).toString());

    imapCapabilitiesBlacklist->setText(s.value(SettingsNames::imapBlacklistedCapabilities).toStringList().join(QStringLiteral(" ")));
    imapUseSystemProxy->setChecked(s.value(SettingsNames::imapUseSystemProxy, true).toBool());
    imapNeedsNetwork->setChecked(s.value(SettingsNames::imapNeedsNetwork, true).toBool());
    imapIdleRenewal->setValue(s.value(SettingsNames::imapIdleRenewal, QVariant(29)).toInt());
    imapNumberRefreshInterval->setValue(m_account->numberRefreshInterval());
    accountIcon->setText(s.value(SettingsNames::imapAccountIcon).toString());
    archiveFolderName->setText(s.value(SettingsNames::imapArchiveFolderName).toString().isEmpty() ?
        SettingsNames::imapDefaultArchiveFolderName : s.value(SettingsNames::imapArchiveFolderName).toString());
    // Which version information this account reveals to its server, so it belongs
    // here rather than among the application-wide options it used to sit in
    revealTrojitaVersions->setChecked(s.value(SettingsNames::interopRevealVersions, QVariant(true)).toBool());

    m_imapPort = s.value(SettingsNames::imapPortKey, QString::number(defaultImapPort)).value<quint16>();
}

void ImapPage::slotSetPassword()
{
    imapPass->setText(m_pwWatcher->password());
}

void ImapPage::changePort()
{
    imapPort->setText(QString::number(encryption->currentIndex() == SSL ? Common::PORT_IMAPS : Common::PORT_IMAP));
}

void ImapPage::updateWidgets()
{
    QFormLayout *lay = formLayout;
    Q_ASSERT(lay);

    switch (method->currentIndex()) {
    case NETWORK:
        imapHost->setVisible(true);
        imapPort->setVisible(true);
        encryption->setVisible(true);
        lay->labelForField(imapHost)->setVisible(true);
        lay->labelForField(imapPort)->setVisible(true);
        lay->labelForField(encryption)->setVisible(true);
        processPath->setVisible(false);
        lay->labelForField(processPath)->setVisible(false);
        imapUseSystemProxy->setVisible(true);
        lay->labelForField(imapUseSystemProxy)->setVisible(true);
        // the "needs network" can very well apply to accounts using "local process" via SSH, so it is not disabled here
        break;
    default:
        imapHost->setVisible(false);
        imapPort->setVisible(false);
        encryption->setVisible(false);
        lay->labelForField(imapHost)->setVisible(false);
        lay->labelForField(imapPort)->setVisible(false);
        lay->labelForField(encryption)->setVisible(false);
        processPath->setVisible(true);
        lay->labelForField(processPath)->setVisible(true);
        imapUseSystemProxy->setVisible(false);
        lay->labelForField(imapUseSystemProxy)->setVisible(false);
    }

    switch (encryption->currentIndex()) {
    case NONE:
    case STARTTLS:
        if (imapPort->text().isEmpty() || imapPort->text() == QString::number(Common::PORT_IMAPS))
            imapPort->setText(QString::number(Common::PORT_IMAP));
        break;
    default:
        if (imapPort->text().isEmpty() || imapPort->text() == QString::number(Common::PORT_IMAP))
            imapPort->setText(QString::number(Common::PORT_IMAPS));
    }

    if (!m_pwWatcher->isPluginAvailable())
        imapPass->setText(QString());

    passwordWarning->setVisible(!imapPass->text().isEmpty());
    if (m_pwWatcher->isStorageEncrypted()) {
        passwordWarning->setStyleSheet(QString());
        passwordWarning->setText(tr("This password will be saved in encrypted storage. "
            "If you do not enter password here, Trojitá will prompt for one when needed."));
    } else {
        passwordWarning->setStyleSheet(SettingsDialog::warningStyleSheet);
        passwordWarning->setText(tr("This password will be saved in clear text. "
            "If you do not enter password here, Trojitá will prompt for one when needed."));
    }

    passwordPluginStatus->setVisible(!m_pwWatcher->isPluginAvailable() || m_pwWatcher->isWaitingForPlugin() || !m_pwWatcher->didReadOk() || !m_pwWatcher->didWriteOk());
    passwordPluginStatus->setText(m_pwWatcher->progressMessage());

    imapPass->setEnabled(m_pwWatcher->isPluginAvailable() && !m_pwWatcher->isWaitingForPlugin());
    imapPassLabel->setEnabled(m_pwWatcher->isPluginAvailable() && !m_pwWatcher->isWaitingForPlugin());

    emit widgetsUpdated();
}

void ImapPage::save(QSettings &)
{
    // Everything on this page belongs to the account, not to the application
    auto &s = *m_accountSettings;

    using Common::SettingsNames;
    if (s.value(SettingsNames::imapHostKey) != imapHost->text()) {
        s.remove(Common::SettingsNames::imapSslPemPubKey);
    }
    switch (method->currentIndex()) {
    case NETWORK:
        if (imapHost->text().isEmpty()) {
            s.remove(SettingsNames::imapMethodKey);
        } else if (encryption->currentIndex() == NONE){
            s.setValue(SettingsNames::imapMethodKey, SettingsNames::methodTCP);
            s.setValue(SettingsNames::imapStartTlsKey, false);
        } else if (encryption->currentIndex() == STARTTLS){
            s.setValue(SettingsNames::imapMethodKey, SettingsNames::methodTCP);
            s.setValue(SettingsNames::imapStartTlsKey, true);
        } else {
            s.setValue(SettingsNames::imapMethodKey, SettingsNames::methodSSL);
            s.setValue(SettingsNames::imapStartTlsKey, true);
        }
        s.setValue(SettingsNames::imapHostKey, imapHost->text());
        s.setValue(SettingsNames::imapPortKey, imapPort->text());
        s.setValue(SettingsNames::imapUseSystemProxy, imapUseSystemProxy->isChecked());
        break;
    default:
        if (processPath->text().isEmpty()) {
            s.remove(SettingsNames::imapMethodKey);
        } else {
            s.setValue(SettingsNames::imapMethodKey, SettingsNames::methodProcess);
        }
        s.setValue(SettingsNames::imapProcessKey, processPath->text());
    }
    s.setValue(SettingsNames::imapUserKey, imapUser->text());
    s.setValue(SettingsNames::imapBlacklistedCapabilities, imapCapabilitiesBlacklist->text().split(QStringLiteral(" ")));
    s.setValue(SettingsNames::imapNeedsNetwork, imapNeedsNetwork->isChecked());
    s.setValue(SettingsNames::imapIdleRenewal, imapIdleRenewal->value());
    s.setValue(SettingsNames::interopRevealVersions, revealTrojitaVersions->isChecked());
    // The account this page belongs to, not whichever one the window happens to show
    m_account->setNumberRefreshInterval(imapNumberRefreshInterval->value());

    s.setValue(SettingsNames::imapAccountIcon, accountIcon->text().isEmpty() ? QVariant() : QVariant(accountIcon->text()));
    s.setValue(SettingsNames::imapArchiveFolderName, archiveFolderName->text());

    if (m_pwWatcher->isPluginAvailable() && !m_pwWatcher->isWaitingForPlugin()) {
        m_pwWatcher->setPassword(imapPass->text());
    } else {
        emit saved();
    }
}

QWidget *ImapPage::asWidget()
{
    return this;
}

bool ImapPage::checkValidity() const
{
    switch (method->currentIndex()) {
    case NETWORK:
        // We don't require the username, and that's on purpose. Some servers *could* possibly support PREAUTH :)
        if (checkProblemWithEmptyTextField(imapHost, tr("The IMAP server hostname is missing here")))
            return false;
        break;
    default:
        // PREAUTH must definitely be supported here -- think imap-over-ssh-with-ssh-keys etc.
        if (checkProblemWithEmptyTextField(processPath,
                               tr("The command line to the IMAP server is missing here. Perhaps you need to use SSL or TCP?"))) {
            return false;
        }
        break;
    }
    return true;
}

void ImapPage::maybeShowPortWarning()
{
    if (method->currentIndex() == PROCESS) {
        portWarning->setVisible(false);
        return;
    }

    if (encryption->currentIndex() == SSL) {
        portWarning->setVisible(imapPort->text() != QString::number(Common::PORT_IMAPS));
        portWarning->setText(tr("This port is nonstandard. The default port for IMAP secured over SSL/TLS is %1.").arg(Common::PORT_IMAPS));
    } else {
        portWarning->setVisible(imapPort->text() != QString::number(Common::PORT_IMAP));
        if (encryption->currentIndex() == STARTTLS) {
            portWarning->setText(tr("This port is nonstandard. The default port for IMAP secured via STARTTLS is %1.").arg(Common::PORT_IMAP));
        } else {
            portWarning->setText(tr("This port is nonstandard. The default port for IMAP over cleartext is %1.").arg(Common::PORT_IMAP));
        }
    }
}

bool ImapPage::passwordFailures(QString &message) const
{
    if (!m_pwWatcher->isPluginAvailable() || m_pwWatcher->isWaitingForPlugin() || m_pwWatcher->didWriteOk()) {
        return false;
    } else {
        message = m_pwWatcher->progressMessage();
        return true;
    }
}


CachePage::CachePage(QWidget *parent, Imap::ImapAccess *account): QScrollArea(parent), Ui_CachePage(),
    m_accountSettings(account->settings())
{
    Q_ASSERT(account);
    Ui_CachePage::setupUi(this);

    loadFromAccount();

    connect(offlineNope, &QAbstractButton::clicked, this, &CachePage::updateWidgets);
    connect(offlineXDays, &QAbstractButton::clicked, this, &CachePage::updateWidgets);
    connect(offlineEverything, &QAbstractButton::clicked, this, &CachePage::updateWidgets);
}

/** @short Fill the widgets from the account this page belongs to */
void CachePage::loadFromAccount()
{
    using Common::SettingsNames;
    auto &s = *m_accountSettings;

    QString val = s.value(SettingsNames::cacheOfflineKey).toString();
    if (val == SettingsNames::cacheOfflineAll) {
        offlineEverything->setChecked(true);
    } else if (val == SettingsNames::cacheOfflineNone) {
        offlineNope->setChecked(true);
    } else {
        offlineXDays->setChecked(true);
    }

    offlineNumberOfDays->setValue(s.value(SettingsNames::cacheOfflineNumberDaysKey, QVariant(30)).toInt());

    val = s.value(SettingsNames::watchedFoldersKey).toString();
    if (val == Common::SettingsNames::watchAll) {
        watchAll->setChecked(true);
    } else if (val == Common::SettingsNames::watchSubscribed) {
        watchSubscribed->setChecked(true);
    } else {
        watchInbox->setChecked(true);
    }

    updateWidgets();
}

void CachePage::updateWidgets()
{
    offlineNumberOfDays->setEnabled(offlineXDays->isChecked());
    emit widgetsUpdated();
}

void CachePage::save(QSettings &)
{
    // Everything on this page belongs to the account, not to the application
    auto &s = *m_accountSettings;

    using Common::SettingsNames;

    if (offlineEverything->isChecked())
        s.setValue(SettingsNames::cacheOfflineKey, SettingsNames::cacheOfflineAll);
    else if (offlineXDays->isChecked())
        s.setValue(SettingsNames::cacheOfflineKey, SettingsNames::cacheOfflineXDays);
    else
        s.setValue(SettingsNames::cacheOfflineKey, SettingsNames::cacheOfflineNone);

    s.setValue(SettingsNames::cacheOfflineNumberDaysKey, offlineNumberOfDays->value());

    if (watchAll->isChecked()) {
        s.setValue(SettingsNames::watchedFoldersKey, SettingsNames::watchAll);
    } else if (watchSubscribed->isChecked()) {
        s.setValue(SettingsNames::watchedFoldersKey, SettingsNames::watchSubscribed);
    } else {
        s.setValue(SettingsNames::watchedFoldersKey, SettingsNames::watchOnlyInbox);
    }

    emit saved();
}

QWidget *CachePage::asWidget()
{
    return this;
}

bool CachePage::checkValidity() const
{
    // Nothing really special for this class
    return true;
}

bool CachePage::passwordFailures(QString &message) const
{
    Q_UNUSED(message);
    return false;
}

OutgoingPage::OutgoingPage(SettingsDialog *parent, Imap::ImapAccess *account)
    : QScrollArea(parent), Ui_OutgoingPage(), m_parent(parent)
{
    Q_ASSERT(account);
    using Common::SettingsNames;
    Ui_OutgoingPage::setupUi(this);

    portWarningLabel->setStyleSheet(SettingsDialog::warningStyleSheet);

    method->insertItem(NETWORK, tr("Network"));
    method->insertItem(SENDMAIL, tr("Local sendmail-compatible"));
    method->insertItem(IMAP_SENDMAIL, tr("IMAP SENDMAIL Extension"));;

    encryption->insertItem(SMTP, tr("No encryption"));
    encryption->insertItem(SMTP_STARTTLS, tr("Use encryption (STARTTLS)"));
    encryption->insertItem(SSMTP, tr("Force encryption (TLS)"));
    encryption->setCurrentIndex(SSMTP);

    // These follow the widgets rather than the account, so they are wired once
    connect(method, static_cast<void (QComboBox::*)(const int)>(&QComboBox::currentIndexChanged), this, &OutgoingPage::slotSetSubmissionMethod);
    connect(encryption, static_cast<void (QComboBox::*)(const int)>(&QComboBox::currentIndexChanged), this, &OutgoingPage::slotSetSubmissionMethod);
    connect(smtpPass, &QLineEdit::textChanged, this, &OutgoingPage::updateWidgets);
    connect(smtpPort, &LineEdit::textEditingFinished, this, &OutgoingPage::setPortByText);

    const QString accountId = account->settings()->accountId();

    // The SMTP settings and the password watcher belong to this one account, for as
    // long as this page exists
    m_smtpAccountSettings = new MSA::Account(this, account->settings()->globalSettings(), accountId);
    auto *ctx = this;

    connect(m_smtpAccountSettings, &MSA::Account::submissionMethodChanged, ctx, [this]() { updateWidgets(); });
    connect(m_smtpAccountSettings, &MSA::Account::saveToImapChanged, ctx, [this]() { updateWidgets(); });
    connect(m_smtpAccountSettings, &MSA::Account::authenticateEnabledChanged, ctx, [this]() { updateWidgets(); });
    connect(m_smtpAccountSettings, &MSA::Account::reuseImapAuthenticationChanged, ctx, [this]() { updateWidgets(); });
    connect(m_smtpAccountSettings, &MSA::Account::showPortWarning, ctx, [this](const QString &w) { showPortWarning(w); });
    connect(smtpHost, &LineEdit::textEditingFinished, ctx, [this](const QString &v) { m_smtpAccountSettings->setServer(v); });
    connect(smtpUser, &LineEdit::textEditingFinished, ctx, [this](const QString &v) { m_smtpAccountSettings->setUsername(v); });
    connect(smtpAuth, &QAbstractButton::toggled, ctx, [this](bool v) { m_smtpAccountSettings->setAuthenticateEnabled(v); });
    connect(smtpAuthReuseImapCreds, &QAbstractButton::toggled, ctx, [this](bool v) { m_smtpAccountSettings->setReuseImapAuthentication(v); });
    connect(saveToImap, &QAbstractButton::toggled, ctx, [this](bool v) { m_smtpAccountSettings->setSaveToImap(v); });
    connect(saveFolderName, &LineEdit::textEditingFinished, ctx, [this](const QString &v) { m_smtpAccountSettings->setSentMailboxName(v); });
    connect(smtpBurl, &QAbstractButton::toggled, ctx, [this](bool v) { m_smtpAccountSettings->setUseBurl(v); });
    connect(sendmail, &LineEdit::textEditingFinished, ctx, [this](const QString &v) { m_smtpAccountSettings->setPathToSendmail(v); });

    m_pwWatcher = new UiUtils::PasswordWatcher(this, m_parent->pluginManager(),
                                               accountId, QStringLiteral("smtp"));
    connect(m_pwWatcher, &UiUtils::PasswordWatcher::stateChanged, ctx, [this]() { updateWidgets(); });
    connect(m_pwWatcher, &UiUtils::PasswordWatcher::savingFailed, ctx, [this]() { emit saved(); });
    connect(m_pwWatcher, &UiUtils::PasswordWatcher::savingDone, ctx, [this]() { emit saved(); });
    connect(m_pwWatcher, &UiUtils::PasswordWatcher::readingDone, ctx, [this]() { slotSetPassword(); });
    connect(m_parent, &SettingsDialog::reloadPasswordsRequested, ctx, [this]() {
        smtpPass->clear();
        m_pwWatcher->reloadPassword();
    });

    smtpPass->clear();
    updateWidgets();
}

void OutgoingPage::slotSetPassword()
{
    smtpPass->setText(m_pwWatcher->password());
}

void OutgoingPage::slotSetSubmissionMethod()
{
    switch (method->currentIndex()) {
    case SENDMAIL:
        m_smtpAccountSettings->setSubmissionMethod(MSA::Account::Method::SENDMAIL);
        break;
    case IMAP_SENDMAIL:
        m_smtpAccountSettings->setSubmissionMethod(MSA::Account::Method::IMAP_SENDMAIL);
        break;
    case NETWORK:
        switch (encryption->currentIndex()) {
        case SMTP:
            m_smtpAccountSettings->setSubmissionMethod(MSA::Account::Method::SMTP);
            break;
        case SMTP_STARTTLS:
            m_smtpAccountSettings->setSubmissionMethod(MSA::Account::Method::SMTP_STARTTLS);
            break;
        case SSMTP:
            m_smtpAccountSettings->setSubmissionMethod(MSA::Account::Method::SSMTP);
            break;
        }
        break;
    default:
        Q_ASSERT(false);
    }
    // Toggle the default ports upon changing the delivery method
    smtpPort->setText(QString::number(m_smtpAccountSettings->port()));
}

void OutgoingPage::setPortByText(const QString &text)
{
    m_smtpAccountSettings->setPort(text.toUShort());
}

void OutgoingPage::updateWidgets()
{
    QFormLayout *lay = formLayout;
    Q_ASSERT(lay);

    switch (m_smtpAccountSettings->submissionMethod()) {
    case MSA::Account::Method::SMTP:
        method->setCurrentIndex(NETWORK);
        encryption->setCurrentIndex(SMTP);
        break;
    case MSA::Account::Method::SMTP_STARTTLS:
        method->setCurrentIndex(NETWORK);
        encryption->setCurrentIndex(SMTP_STARTTLS);
        break;
    case MSA::Account::Method::SSMTP:
        method->setCurrentIndex(NETWORK);
        encryption->setCurrentIndex(SSMTP);
        break;
    case MSA::Account::Method::SENDMAIL:
        method->setCurrentIndex(SENDMAIL);
        encryption->setVisible(false);
        encryptionLabel->setVisible(false);
        break;
    case MSA::Account::Method::IMAP_SENDMAIL:
        method->setCurrentIndex(IMAP_SENDMAIL);
        encryption->setVisible(false);
        encryptionLabel->setVisible(false);
        break;
    }

    switch (m_smtpAccountSettings->submissionMethod()) {
    case MSA::Account::Method::SMTP:
    case MSA::Account::Method::SMTP_STARTTLS:
    case MSA::Account::Method::SSMTP:
    {
        encryption->setVisible(true);
        encryptionLabel->setVisible(true);
        smtpHost->setVisible(true);
        lay->labelForField(smtpHost)->setVisible(true);
        smtpHost->setText(m_smtpAccountSettings->server());
        smtpPort->setVisible(true);
        lay->labelForField(smtpPort)->setVisible(true);
        smtpPort->setText(QString::number(m_smtpAccountSettings->port()));
        smtpPort->setValidator(new QIntValidator(1, 65535, this));
        smtpAuth->setVisible(true);
        lay->labelForField(smtpAuth)->setVisible(true);
        bool authEnabled = m_smtpAccountSettings->authenticateEnabled();
        smtpAuth->setChecked(authEnabled);
        smtpAuthReuseImapCreds->setVisible(authEnabled);
        lay->labelForField(smtpAuthReuseImapCreds)->setVisible(authEnabled);
        bool reuseImapCreds = m_smtpAccountSettings->reuseImapAuthentication();
        smtpAuthReuseImapCreds->setChecked(reuseImapCreds);
        smtpUser->setVisible(authEnabled && !reuseImapCreds);
        lay->labelForField(smtpUser)->setVisible(authEnabled && !reuseImapCreds);
        smtpUser->setText(m_smtpAccountSettings->username());
        sendmail->setVisible(false);
        lay->labelForField(sendmail)->setVisible(false);
        saveToImap->setVisible(true);
        lay->labelForField(saveToImap)->setVisible(true);
        saveToImap->setChecked(m_smtpAccountSettings->saveToImap());
        smtpBurl->setVisible(saveToImap->isChecked());
        lay->labelForField(smtpBurl)->setVisible(saveToImap->isChecked());
        smtpBurl->setChecked(m_smtpAccountSettings->useBurl());

        if (!m_pwWatcher->isPluginAvailable())
            smtpPass->setText(QString());

        passwordWarning->setVisible(authEnabled && !reuseImapCreds && !smtpPass->text().isEmpty());
        if (m_pwWatcher->isStorageEncrypted()) {
            passwordWarning->setStyleSheet(QString());
            passwordWarning->setText(tr("This password will be saved in encrypted storage. "
                "If you do not enter password here, Trojitá will prompt for one when needed."));
        } else {
            passwordWarning->setStyleSheet(SettingsDialog::warningStyleSheet);
            passwordWarning->setText(tr("This password will be saved in clear text. "
                "If you do not enter password here, Trojitá will prompt for one when needed."));
        }

        passwordPluginStatus->setVisible(authEnabled && !reuseImapCreds &&
                                         (!m_pwWatcher->isPluginAvailable() || m_pwWatcher->isWaitingForPlugin() || !m_pwWatcher->didReadOk() || !m_pwWatcher->didWriteOk()));
        passwordPluginStatus->setText(m_pwWatcher->progressMessage());

        smtpPass->setVisible(authEnabled && !reuseImapCreds);
        smtpPass->setEnabled(m_pwWatcher->isPluginAvailable() && !m_pwWatcher->isWaitingForPlugin());
        lay->labelForField(smtpPass)->setVisible(authEnabled && !reuseImapCreds);
        lay->labelForField(smtpPass)->setEnabled(m_pwWatcher->isPluginAvailable() && !m_pwWatcher->isWaitingForPlugin());

        break;
    }
    case MSA::Account::Method::SENDMAIL:
    case MSA::Account::Method::IMAP_SENDMAIL:
        encryption->setVisible(false);
        encryptionLabel->setVisible(false);
        smtpHost->setVisible(false);
        lay->labelForField(smtpHost)->setVisible(false);
        smtpPort->setVisible(false);
        lay->labelForField(smtpPort)->setVisible(false);
        showPortWarning(QString());
        smtpAuth->setVisible(false);
        lay->labelForField(smtpAuth)->setVisible(false);
        smtpUser->setVisible(false);
        lay->labelForField(smtpUser)->setVisible(false);
        smtpPass->setVisible(false);
        lay->labelForField(smtpPass)->setVisible(false);
        passwordWarning->setVisible(false);
        passwordPluginStatus->setVisible(false);
        if (m_smtpAccountSettings->submissionMethod() == MSA::Account::Method::SENDMAIL) {
            sendmail->setVisible(true);
            lay->labelForField(sendmail)->setVisible(true);
            sendmail->setText(m_smtpAccountSettings->pathToSendmail());
            if (sendmail->text().isEmpty())
                sendmail->setText(Common::SettingsNames::sendmailDefaultCmd);
            saveToImap->setVisible(true);
            saveToImap->setChecked(m_smtpAccountSettings->saveToImap());
            lay->labelForField(saveToImap)->setVisible(true);
        } else {
            sendmail->setVisible(false);
            lay->labelForField(sendmail)->setVisible(false);
            saveToImap->setChecked(true);
            saveToImap->setVisible(false);
            lay->labelForField(saveToImap)->setVisible(false);
        }
        smtpBurl->setVisible(false);
        lay->labelForField(smtpBurl)->setVisible(false);
        smtpBurl->setChecked(m_smtpAccountSettings->useBurl());
        passwordPluginStatus->setVisible(false);
    }
    saveFolderName->setVisible(saveToImap->isChecked());
    lay->labelForField(saveFolderName)->setVisible(saveToImap->isChecked());
    saveFolderName->setText(m_smtpAccountSettings->sentMailboxName());

    emit widgetsUpdated();

}

void OutgoingPage::save(QSettings &s)
{
    m_smtpAccountSettings->saveSettings();

    if (smtpAuth->isVisibleTo(this) && smtpAuth->isChecked() && m_pwWatcher->isPluginAvailable() && !m_pwWatcher->isWaitingForPlugin()) {
        m_pwWatcher->setPassword(smtpPass->text());
    } else {
        emit saved();
    }
}

void OutgoingPage::showPortWarning(const QString &warning)
{
    if (!warning.isEmpty()) {
        portWarningLabel->setVisible(true);
        portWarningLabel->setText(warning);
    } else {
        portWarningLabel->setVisible(false);
    }

}

QWidget *OutgoingPage::asWidget()
{
    return this;
}

bool OutgoingPage::checkValidity() const
{
    switch (m_smtpAccountSettings->submissionMethod()) {
    case MSA::Account::Method::SMTP:
    case MSA::Account::Method::SMTP_STARTTLS:
    case MSA::Account::Method::SSMTP:
        if (checkProblemWithEmptyTextField(smtpHost, tr("The SMTP server hostname is missing here")))
            return false;
        if (smtpAuth->isChecked() && !smtpAuthReuseImapCreds->isChecked() && checkProblemWithEmptyTextField(smtpUser, tr("The SMTP username is missing here")))
            return false;
        break;
    case MSA::Account::Method::SENDMAIL:
        if (checkProblemWithEmptyTextField(sendmail, tr("The SMTP server hostname is missing here")))
            return false;
        break;
    case MSA::Account::Method::IMAP_SENDMAIL:
        break;
    }

    if (saveToImap->isChecked() && checkProblemWithEmptyTextField(saveFolderName, tr("Please specify the folder name here")))
        return false;

    return true;
}

bool OutgoingPage::passwordFailures(QString &message) const
{
    // The const_cast is needed as Qt4 does not define the arguement of isVisibleTo as const
    if (!smtpAuth->isVisibleTo(const_cast<Gui::OutgoingPage*>(this)) || !smtpAuth->isChecked() || !m_pwWatcher->isPluginAvailable() || m_pwWatcher->isWaitingForPlugin() || m_pwWatcher->didWriteOk()) {
        return false;
    } else {
        message = m_pwWatcher->progressMessage();
        return true;
    }
}

}
