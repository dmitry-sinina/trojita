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

#include "PlainTextFindBar.h"

#include <QApplication>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextCursor>
#include <QToolButton>

#include "UiUtils/Color.h"
#include "UiUtils/IconLoader.h"

namespace Gui {

PlainTextFindBar::PlainTextFindBar(QPlainTextEdit *edit, QWidget *parent)
    : QWidget(parent)
    , m_edit(edit)
    , m_lineEdit(new QLineEdit(this))
    , m_matchCase(new QCheckBox(tr("&Match case"), this))
{
    auto layout = new QHBoxLayout(this);
    layout->setContentsMargins(2, 0, 2, 0);

    auto hideButton = new QToolButton(this);
    hideButton->setAutoRaise(true);
    hideButton->setIcon(UiUtils::loadIcon(QStringLiteral("dialog-close")));
    hideButton->setShortcut(tr("Esc"));
    connect(hideButton, &QAbstractButton::clicked, this, &QWidget::hide);
    layout->addWidget(hideButton);

    layout->addWidget(new QLabel(tr("Find:"), this));

    m_lineEdit->setMaximumWidth(250);
    setFocusProxy(m_lineEdit);
    connect(m_lineEdit, &QLineEdit::textChanged, this, &PlainTextFindBar::findNext);
    // Return/Shift+Return/Escape are handled in eventFilter() (see the header):
    // the line edit keeps the focus, so keyPressEvent() on the bar never fires.
    m_lineEdit->installEventFilter(this);
    layout->addWidget(m_lineEdit);

    auto next = new QPushButton(UiUtils::loadIcon(QStringLiteral("go-down")), tr("&Next"), this);
    next->setShortcut(tr("F3"));
    connect(next, &QAbstractButton::clicked, this, &PlainTextFindBar::findNext);
    layout->addWidget(next);

    auto prev = new QPushButton(UiUtils::loadIcon(QStringLiteral("go-up")), tr("&Previous"), this);
    //: Translators: this is a shortcut; button names like Shift should not be localized here.
    prev->setShortcut(tr("Shift+F3"));
    connect(prev, &QAbstractButton::clicked, this, &PlainTextFindBar::findPrevious);
    layout->addWidget(prev);

    m_matchCase->setChecked(false);
    connect(m_matchCase, &QAbstractButton::toggled, this, &PlainTextFindBar::findNext);
    layout->addWidget(m_matchCase);

    layout->addStretch();
    setLayout(layout);

    hide();
}

void PlainTextFindBar::activate()
{
    show();
    m_lineEdit->setFocus();
    m_lineEdit->selectAll();
}

bool PlainTextFindBar::handleNavigationKey(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        hide();
        return true;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (event->modifiers() & Qt::ShiftModifier)
            findPrevious();
        else
            findNext();
        return true;
    }
    return false;
}

void PlainTextFindBar::keyPressEvent(QKeyEvent *event)
{
    if (!handleNavigationKey(event))
        QWidget::keyPressEvent(event);
}

bool PlainTextFindBar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_lineEdit && event->type() == QEvent::KeyPress
            && handleNavigationKey(static_cast<QKeyEvent *>(event))) {
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void PlainTextFindBar::findNext()
{
    find(false);
}

void PlainTextFindBar::findPrevious()
{
    find(true);
}

void PlainTextFindBar::find(bool backward)
{
    if (!m_edit)
        return;

    const QString needle = m_lineEdit->text();
    if (needle.isEmpty()) {
        notifyMatch(true); // nothing to search for, don't flag an error
        return;
    }

    QTextDocument::FindFlags flags;
    if (backward)
        flags |= QTextDocument::FindBackward;
    if (m_matchCase->isChecked())
        flags |= QTextDocument::FindCaseSensitively;

    bool found = m_edit->find(needle, flags);
    if (!found) {
        // Wrap around: restart from the far end and try once more.
        QTextCursor cursor = m_edit->textCursor();
        cursor.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
        m_edit->setTextCursor(cursor);
        found = m_edit->find(needle, flags);
    }
    notifyMatch(found);
}

void PlainTextFindBar::notifyMatch(bool match)
{
    if (m_lineEdit->text().isEmpty()) {
        m_lineEdit->setPalette(QPalette());
        return;
    }
    const QColor tint = match ? QColor(0, 0xff, 0, 0x20) : QColor(0xff, 0, 0, 0x20);
    // Tint on top of the theme palette (via QApplication::palette) rather than a
    // fresh default QPalette, so the feedback colour stays correct under dark
    // themes. We deliberately do NOT start from m_lineEdit->palette(), which may
    // already carry a previous tint and would compound across successive searches.
    QPalette p = QApplication::palette(m_lineEdit);
    p.setColor(QPalette::Base, UiUtils::tintColor(p.color(QPalette::Base), tint));
    m_lineEdit->setPalette(p);
}

}
