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

#include "Common/AccountSettings.h"
#include "Common/SettingsNames.h"

namespace Common {

AccountSettings::AccountSettings(QSettings *settings, const QString &accountId)
    : m_settings(settings)
    , m_accountId(accountId)
    , m_prefix(groupFor(accountId) + QLatin1Char('/'))
{
    Q_ASSERT(m_settings);
    Q_ASSERT(!accountId.isEmpty());
}

QString AccountSettings::groupFor(const QString &accountId)
{
    return SettingsNames::accountsGroup + QLatin1Char('/') + accountId;
}

QVariant AccountSettings::value(const QString &key, const QVariant &defaultValue) const
{
    return m_settings->value(m_prefix + key, defaultValue);
}

void AccountSettings::setValue(const QString &key, const QVariant &value)
{
    m_settings->setValue(m_prefix + key, value);
}

bool AccountSettings::contains(const QString &key) const
{
    return m_settings->contains(m_prefix + key);
}

void AccountSettings::remove(const QString &key)
{
    m_settings->remove(m_prefix + key);
}

QString AccountSettings::accountId() const
{
    return m_accountId;
}

QString AccountSettings::absoluteKey(const QString &key) const
{
    return m_prefix + key;
}

QSettings *AccountSettings::globalSettings() const
{
    return m_settings;
}

}
