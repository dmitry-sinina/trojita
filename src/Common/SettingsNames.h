/* Copyright (C) 2006 - 2014 Jan Kundrát <jkt@flaska.net>
   Copyright (C) 2014        Luke Dashjr <luke+trojita@dashjr.org>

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
#ifndef SETTINGSNAMES_H
#define SETTINGSNAMES_H

#include <QString>
#include <QStringList>

namespace Common
{

struct SettingsNames {
    static const QString identitiesKey, realNameKey, addressKey, organisationKey, signatureKey, obsRealNameKey, obsAddressKey;
    static const QString favoriteTagsKey, tagNameKey, tagColorKey;
    static const QString msaMethodKey, methodSMTP, methodSSMTP, methodSENDMAIL, methodImapSendmail, smtpHostKey,
           smtpPortKey, smtpAuthKey, smtpStartTlsKey, smtpUserKey, smtpAuthReuseImapCredsKey,
           sendmailKey, sendmailDefaultCmd;
    static const QString imapMethodKey, methodTCP, methodSSL, methodProcess, imapHostKey,
           imapPortKey, imapStartTlsKey, imapUserKey, imapProcessKey, imapStartMode, netOffline, netExpensive, netOnline,
           obsImapStartOffline, obsImapSslPemCertificate, imapSslPemPubKey,
           imapBlacklistedCapabilities, imapUseSystemProxy, imapNeedsNetwork, imapNumberRefreshInterval,
           imapAccountIcon, imapArchiveFolderName, imapDefaultArchiveFolderName;
    static const QString composerSaveToImapKey, composerImapSentKey, smtpUseBurlKey;
    static const QString cacheMetadataKey, cacheMetadataMemory,
           cacheOfflineKey, cacheOfflineNone, cacheOfflineXDays, cacheOfflineAll, cacheOfflineNumberDaysKey;
    static const QString watchedFoldersKey, watchOnlyInbox, watchSubscribed, watchAll;
    static const QString guiMsgListShowThreading;
    static const QString guiMsgListHideRead;
    static const QString guiMailboxListShowOnlySubscribed;
    static const QString guiPreferPlaintextRendering;
    static const QString guiMainWindowLayout, guiMainWindowLayoutCompact, guiMainWindowLayoutWide, guiMainWindowLayoutOneAtTime;
    static const QString geometry;
    static const QString windowState;
    static const QString mainVSplitterState;
    static const QString mainHSplitterState;
    static const QString messageListState;
    static const QString messageListHeader;
    static const QString columnWidth;
    static const QString menubarVisible;
    static const QString guiSizesInMainWinWhenCompact, guiSizesInMainWinWhenWide, guiSizesInaMainWinWhenOneAtATime;
    static const QString guiAllowRawSearch;
    static const QString guiExpandedMailboxes;
    static const QString guiShowSystray, guiOnSystrayClose, guiStartMinimized;
    static const QString knownEmailsKey;
    static const QString addressbookPlugin, passwordPlugin, spellcheckerPlugin;
    static const QString imapIdleRenewal;
    static const QString autoMarkReadEnabled, autoMarkReadSeconds;
    static const QString interopRevealVersions;
    static const QString completeMessageWidgetGeometry;
    static const QString mboxDropAction;
    static const QString msgViewColorScheme;
    static const QString settingsVersion;

    /** @short Top-level group under which every account's own settings live

    Full keys look like "accounts/account-0/imap.host". Note that this is
    deliberately *not* versioned by SettingsNames::settingsVersion, which already
    tracks an unrelated migration of the saved window layout.
    */
    static const QString accountsGroup;
    /** @short Schema version of the per-account on-disk layout

    Counter for the migration ladder in Imap::migrateAccountLayout(), in the spirit
    of the one SQLCache::open() runs for the cache database:

      0 -- pre-multi-account: every setting at the top level, the cache in the
           cache root
      1 -- account-owned settings live below accountsGroup
      2 -- the account's cache lives in its own directory below the cache root
      3 -- the set of accounts is listed in accountsList
      4 -- sender identities belong to an account rather than to the application
    */
    static const QString accountsSchemaVersion;
    /** @short The layout version this build writes */
    static const int accountsSchemaCurrent = 4;
    /** @short The account id the single pre-multi-account configuration migrates to

    Matches the account id which UiUtils::PasswordWatcher has always passed to the
    password plugins, so stored passwords keep resolving after the migration.
    */
    static const QString firstAccountId;

    /** @short Ordered list of the configured account ids

    Deliberately a plain key rather than a QSettings array: an array named
    "accounts" would write accounts/1/..., colliding with the accounts/<id>/ groups.
    */
    static const QString accountsList;
    /** @short The user-visible, renameable name of an account, relative to its group */
    static const QString accountDisplayName;
    /** @short Counter for allocating account ids

    Monotonic on purpose: an id names a cache directory and an entry in the password
    store, and deleting either can fail, so an id is never handed out twice even
    after its account has been removed.
    */
    static const QString accountsNextId;
    /** @short Which account the window was showing when it last closed

    Application-wide rather than per account, and only a hint: if it names an account
    which no longer exists, the first one is shown instead.
    */
    static const QString guiCurrentAccount;

    /** @short Every key which belongs to one account rather than to the application

    Used by the migration; keep in sync when adding account-scoped settings.
    */
    static QStringList perAccountKeys();
};

}

#endif // SETTINGSNAMES_H
