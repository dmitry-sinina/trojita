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

#ifndef TEST_STARTUPCONFIGS
#define TEST_STARTUPCONFIGS

#include <QtCore/QObject>

/** @short AccountsManager against the configuration shapes found in the wild

Zero accounts is a state the user can reach by deleting the last one, and the shapes
below are the ones which actually broke: an empty registry read back as a list holding
one empty string, a registry naming an account whose settings are gone, and a
configuration predating the registry entirely.
*/
class StartupConfigsTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    /** @short An empty registry really means no accounts, and stays that way */
    void testNoAccounts();
    /** @short ...and is not silently repopulated on the next start */
    void testNoAccountsSurvivesRestart();
    /** @short A registry naming an account with no settings still yields that account */
    void testRegisteredButUnconfigured();
    /** @short A configuration written before the registry existed is adopted */
    void testPreRegistryConfigIsAdopted();
};

#endif
