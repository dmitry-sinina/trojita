/* Copyright (C) 2026 Dmytro Sinina <dmitry.s@yeti-switch.org>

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

#ifndef GUI_PLAINTEXTFINDBAR_H
#define GUI_PLAINTEXTFINDBAR_H

#include <QWidget>

class QCheckBox;
class QLineEdit;
class QPlainTextEdit;

namespace Gui {

/** @short A small incremental find bar for a QPlainTextEdit

Used by the message-source and message-headers windows, which display plain text
and therefore cannot use the QWebEngine-based Gui::FindBar.
*/
class PlainTextFindBar : public QWidget
{
    Q_OBJECT
public:
    explicit PlainTextFindBar(QPlainTextEdit *edit, QWidget *parent = nullptr);

public slots:
    /** @short Show the bar and give it the keyboard focus (e.g. on Ctrl+F). */
    void activate();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    // The line edit holds the keyboard focus while the bar is active, so our own
    // keyPressEvent() never sees Return/Shift+Return/Escape; we filter them off the
    // line edit instead.
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    /** @short Handle the find-bar navigation keys; returns true if consumed. */
    bool handleNavigationKey(QKeyEvent *event);

private slots:
    void findNext();
    void findPrevious();

private:
    void find(bool backward);
    void notifyMatch(bool match);

    QPlainTextEdit *m_edit;
    QLineEdit *m_lineEdit;
    QCheckBox *m_matchCase;
};

}

#endif
