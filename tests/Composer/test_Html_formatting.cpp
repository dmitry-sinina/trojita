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

#include "test_Html_formatting.h"

#include <QtTest>
#include <QTextDocument>

#include "Composer/Recipients.h"
#include "Composer/ReplaceSignature.h"
#include "Composer/SenderIdentitiesModel.h"
#include "Composer/SubjectMangling.h"


Q_DECLARE_METATYPE(QList<QUrl>)

static QString visualizeWhitespace(QString s)
{
    return s.replace(QLatin1Char(' '),
                     // U+00B7, a middle dot
                     QChar(0x00b7));
}

/** @short Test that conversion of plaintext mail to HTML works reasonably well */
void HtmlFormattingTest::testPlainTextFormattingFlowed()
{
    QFETCH(QString, plaintext);
    QFETCH(QString, htmlFlowed);
    QFETCH(QString, htmlNotFlowed);

    QCOMPARE(visualizeWhitespace(UiUtils::plainTextToHtml(plaintext, UiUtils::FlowedFormat::FLOWED)),
             visualizeWhitespace(htmlFlowed));
    QCOMPARE(visualizeWhitespace(UiUtils::plainTextToHtml(plaintext, UiUtils::FlowedFormat::PLAIN)),
             visualizeWhitespace(htmlNotFlowed));
}

/** @short Data for testPlainTextFormattingFlowed */
void HtmlFormattingTest::testPlainTextFormattingFlowed_data()
{
    QTest::addColumn<QString>("plaintext");
    QTest::addColumn<QString>("htmlFlowed");
    QTest::addColumn<QString>("htmlNotFlowed");

    QTest::newRow("empty-1") << QString() << QString() << QString();
    QTest::newRow("empty-2") << QStringLiteral("") << QStringLiteral("") << QStringLiteral("");
    QTest::newRow("empty-3") << QStringLiteral("\n") << QStringLiteral("\n") << QStringLiteral("\n");
    QTest::newRow("empty-4") << QStringLiteral("\n\n") << QStringLiteral("\n\n") << QStringLiteral("\n\n");

    QTest::newRow("minimal") << QStringLiteral("ahoj") << QStringLiteral("ahoj") << QStringLiteral("ahoj");

    QTest::newRow("multiline-trivial-LF") << QStringLiteral("Sample \ntext") << QStringLiteral("Sample text") << QStringLiteral("Sample \ntext");
    QTest::newRow("multiline-trivial-CR") << QStringLiteral("Sample \rtext") << QStringLiteral("Sample \rtext") << QStringLiteral("Sample \rtext");
    QTest::newRow("multiline-trivial-CRLF") << QStringLiteral("Sample \r\ntext") << QStringLiteral("Sample text") << QStringLiteral("Sample \ntext");
    QTest::newRow("multiline-with-empty-lines")
            << QStringLiteral("Sample \ntext.\n\nYay!")
            << QStringLiteral("Sample text.\n\nYay!")
            << QStringLiteral("Sample \ntext.\n\nYay!");

    QTest::newRow("signature-LF")
            << QStringLiteral("Yay.\n-- \nMeh.\n")
            << QStringLiteral("Yay.\n<span class=\"signature\">-- \nMeh.\n</span>")
            << QStringLiteral("Yay.\n<span class=\"signature\">-- \nMeh.\n</span>");
    QTest::newRow("signature-CRLF")
            << QStringLiteral("Yay.\r\n-- \r\nMeh.\r\n")
            << QStringLiteral("Yay.\n<span class=\"signature\">-- \nMeh.\n</span>")
            << QStringLiteral("Yay.\n<span class=\"signature\">-- \nMeh.\n</span>");

    QTest::newRow("gerrit-extra-leading-space")
            << QStringLiteral("Patch Set 2: Code-Review+2\r\n"
                       "\r\n"
                       "> There is no limit on the number of flags which could be present for\r\n"
                       " > a message\r\n"
                       "\r\n"
                       "Ok, checked ::normalizedFlags() - indeed *everything* is implicitly shared =)")
            << QStringLiteral("Patch Set 2: Code-Review+2\n"
                       "\n"
                       "<span class=\"level\"><input type=\"checkbox\" id=\"q1\"/><span class=\"shortquote\"><blockquote><span class=\"quotemarks\">&gt; </span>There is no limit on the number of flags which could be present for\n"
                       "<label for=\"q1\"></label></blockquote></span></span>&gt; a message\n"
                       "\n"
                       "Ok, checked ::normalizedFlags() - indeed <b><span class=\"markup\">*</span>everything<span class=\"markup\">*</span></b> is implicitly shared =)")
            << QStringLiteral("Patch Set 2: Code-Review+2\n"
                       "\n"
                       "<span class=\"level\"><input type=\"checkbox\" id=\"q1\"/><span class=\"shortquote\"><blockquote><span class=\"quotemarks\">&gt; </span>There is no limit on the number of flags which could be present for\n"
                       "<span class=\"quotemarks\">&gt; </span>a message\n"
                       "<label for=\"q1\"></label></blockquote></span></span>\n"
                       "Ok, checked ::normalizedFlags() - indeed <b><span class=\"markup\">*</span>everything<span class=\"markup\">*</span></b> is implicitly shared =)");
}

/** @short Corner cases of the DelSp formatting */
void HtmlFormattingTest::testPlainTextFormattingFlowedDelSp()
{
    QFETCH(QString, plaintext);
    QFETCH(QString, htmlFlowedDelSp);

    QCOMPARE(visualizeWhitespace(UiUtils::plainTextToHtml(plaintext, UiUtils::FlowedFormat::FLOWED_DELSP)),
             visualizeWhitespace(htmlFlowedDelSp));
}

/** @short Data for testPlainTextFormattingFlowedDelSp */
void HtmlFormattingTest::testPlainTextFormattingFlowedDelSp_data()
{
    QTest::addColumn<QString>("plaintext");
    QTest::addColumn<QString>("htmlFlowedDelSp");

    QTest::newRow("delsp-canonical") << QStringLiteral("abc  \r\ndef") << QStringLiteral("abc def");
    QTest::newRow("delsp-just-lf") << QStringLiteral("abc  \ndef") << QStringLiteral("abc def");
    QTest::newRow("delsp-borked-crlf") << QStringLiteral("abc\r\ndef") << QStringLiteral("abc\ndef");
    QTest::newRow("delsp-borked-lf") << QStringLiteral("abc\ndef") << QStringLiteral("abc\ndef");
    QTest::newRow("delsp-single-line-no-crlf") << QStringLiteral("abc ") << QStringLiteral("abc");
    QTest::newRow("delsp-single-line-crlf") << QStringLiteral("abc \r\n") << QStringLiteral("abc\n");
    QTest::newRow("delsp-single-line-lf") << QStringLiteral("abc \n") << QStringLiteral("abc\n");
    QTest::newRow("delsp-single-line-cr") << QStringLiteral("abc \r") << QStringLiteral("abc");
}

void HtmlFormattingTest::testPlainTextFormattingViaHtml()
{
    QFETCH(QString, plaintext);
    QFETCH(QString, html);

    QCOMPARE(UiUtils::plainTextToHtml(plaintext, UiUtils::FlowedFormat::FLOWED), html);
}

void HtmlFormattingTest::testPlainTextFormattingViaHtml_data()
{
    QTest::addColumn<QString>("plaintext");
    QTest::addColumn<QString>("html");

    QTest::newRow("containing-html")
            << QStringLiteral("<p>ahoj &amp; blesmrt</p>")
            << QStringLiteral("&lt;p&gt;ahoj &amp;amp; blesmrt&lt;/p&gt;");
    QTest::newRow("basic-formatting-1") << QStringLiteral("foo bar") << QStringLiteral("foo bar");
    QTest::newRow("basic-formatting-2")
            << QStringLiteral("ahoj *cau* nazdar")
            << QStringLiteral("ahoj <b><span class=\"markup\">*</span>cau<span class=\"markup\">*</span></b> nazdar");
    QTest::newRow("basic-formatting-3")
            << QStringLiteral("/ahoj/ *cau*")
            << QStringLiteral("<i><span class=\"markup\">/</span>ahoj<span class=\"markup\">/</span></i> <b><span class=\"markup\">*</span>cau<span class=\"markup\">*</span></b>");
    QTest::newRow("basic-formatting-4")
            << QStringLiteral("ahoj *_cau_* nazdar")
            << QStringLiteral("ahoj <b><span class=\"markup\">*</span><u><span class=\"markup\">_</span>cau"
                       "<span class=\"markup\">_</span></u><span class=\"markup\">*</span></b> nazdar");
    QTest::newRow("basic-formatting-666")
            << QStringLiteral("foo *bar* _baz_ /pwn/ yay foo@ @bar @ blesmrt")
            << QStringLiteral("foo <b><span class=\"markup\">*</span>bar<span class=\"markup\">*</span></b> "
                       "<u><span class=\"markup\">_</span>baz<span class=\"markup\">_</span></u> "
                       "<i><span class=\"markup\">/</span>pwn<span class=\"markup\">/</span></i> yay foo@ @bar @ blesmrt");
    QTest::newRow("formatting-and-newlines")
            << QStringLiteral("*blesmrt*\ntrojita")
            << QStringLiteral("<b><span class=\"markup\">*</span>blesmrt<span class=\"markup\">*</span></b>\ntrojita");
    QTest::newRow("links")
            << QStringLiteral("ahoj http://pwn:123/foo?bar&baz#nope")
            << QStringLiteral("ahoj <a href=\"http://pwn:123/foo?bar&amp;baz#nope\">http://pwn:123/foo?bar&amp;baz#nope</a>");
    // Test our escaping
    QTest::newRow("escaping-1")
            << QStringLiteral("<>&&gt; § §gt; §para;\n")
            << QStringLiteral("&lt;&gt;&amp;&amp;gt; § §gt; §para;\n");
    // A plaintext actually containing some HTML code -- bug 323390
    QTest::newRow("escaping-html-url-bug-323390")
            << QStringLiteral("<a href=\"http://trojita.flaska.net\">Trojita</a>")
            << QStringLiteral("&lt;a href=&quot;<a href=\"http://trojita.flaska.net\">http://trojita.flaska.net</a>&quot;&gt;Trojita&lt;/a&gt;");
    QTest::newRow("escaping-html-mail-bug-323390")
            << QStringLiteral("some-mail&ad'dr@foo")
            << QStringLiteral("<a href=\"mailto:some-mail&amp;ad'dr@foo\">some-mail&amp;ad'dr@foo</a>");

    QTest::newRow("mailto-1")
            << QStringLiteral("ble.smrt-1_2+3@example.org")
            << QStringLiteral("<a href=\"mailto:ble.smrt-1_2+3@example.org\">ble.smrt-1_2+3@example.org</a>");

    QTest::newRow("multiple-links-on-line")
            << QStringLiteral("Hi,\n"
                              "http://meh/ http://pwn/now foo@bar http://wtf\n"
                              "nothing x@y.org\n"
                              "foo@example.org else\n"
                              "test@domain"
                              )
            << QStringLiteral("Hi,\n"
                              "<a href=\"http://meh/\">http://meh/</a> <a href=\"http://pwn/now\">http://pwn/now</a> "
                                 "<a href=\"mailto:foo@bar\">foo@bar</a> <a href=\"http://wtf\">http://wtf</a>\n"
                              "nothing <a href=\"mailto:x@y.org\">x@y.org</a>\n"
                              "<a href=\"mailto:foo@example.org\">foo@example.org</a> else\n"
                              "<a href=\"mailto:test@domain\">test@domain</a>");

    QTest::newRow("http-link-with-nested-mail-and-formatting-chars")
            << QStringLiteral("http://example.org/meh/yay/?foo=test@example.org\n"
                              "http://example.org/(*checkout*)/pwn\n"
                              "*https://domain.org/yay*")
            << QStringLiteral("<a href=\"http://example.org/meh/yay/?foo=test@example.org\">http://example.org/meh/yay/?foo=test@example.org</a>\n"
                              "<a href=\"http://example.org/(*checkout*)/pwn\">http://example.org/(*checkout*)/pwn</a>\n"
                              "<b><span class=\"markup\">*</span><a href=\"https://domain.org/yay\">https://domain.org/yay</a><span class=\"markup\">*</span></b>");

    QTest::newRow("just-underscores")
            << QStringLiteral("___________")
            << QStringLiteral("___________");

    QTest::newRow("duplicated-formatters")
            << QStringLiteral("__meh__ **blah** //boo//")
            << QStringLiteral("__meh__ **blah** //boo//");

    QTest::newRow("two-but-different")
            << QStringLiteral("_/meh/_ *_blah_* /*boo*/")
            << QStringLiteral("<u><span class=\"markup\">_</span><i><span class=\"markup\">/</span>meh"
                              "<span class=\"markup\">/</span></i><span class=\"markup\">_</span></u> "
                              "<b><span class=\"markup\">*</span><u><span class=\"markup\">_</span>blah"
                              "<span class=\"markup\">_</span></u><span class=\"markup\">*</span></b> "
                              "<i><span class=\"markup\">/</span><b><span class=\"markup\">*</span>boo"
                              "<span class=\"markup\">*</span></b><span class=\"markup\">/</span></i>");
}

/** @short Test that the link recognition in plaintext -> HTML formatting recognizes the interesting links */
void HtmlFormattingTest::testLinkRecognition()
{
    QFETCH(QString, prefix);
    QFETCH(QString, link);
    QFETCH(QString, suffix);

    QString input = prefix + link + suffix;
    QString expected = prefix + QStringLiteral("<a href=\"%1\">%1</a>").arg(link) + suffix;

    QCOMPARE(UiUtils::plainTextToHtml(input, UiUtils::FlowedFormat::PLAIN), expected);
}

/** @short Test data for testLinkRecognition */
void HtmlFormattingTest::testLinkRecognition_data()
{
    QTest::addColumn<QString>("prefix");
    QTest::addColumn<QString>("link");
    QTest::addColumn<QString>("suffix");

    QString empty;
    QString space(QStringLiteral(" "));

    QTest::newRow("basic-http") << empty << QStringLiteral("http://blesmrt") << empty;
    QTest::newRow("basic-https") << empty << QStringLiteral("https://blesmrt") << empty;
    QTest::newRow("parentheses") << QStringLiteral("(") << QStringLiteral("https://blesmrt") << QStringLiteral(")");
    QTest::newRow("url-query") << empty << QStringLiteral("https://blesmrt.trojita/?foo=bar") << empty;
    QTest::newRow("url-fragment") << empty << QStringLiteral("https://blesmrt.trojita/#pwn") << empty;

    QTest::newRow("trailing-dot") << empty << QStringLiteral("http://blesmrt") << QStringLiteral(".");
    QTest::newRow("trailing-dot-2") << empty << QStringLiteral("http://blesmrt") << QStringLiteral(". Foo");
    QTest::newRow("trailing-comma") << empty << QStringLiteral("http://blesmrt") << QStringLiteral(",");
    QTest::newRow("trailing-comma-2") << empty << QStringLiteral("http://blesmrt") << QStringLiteral(", foo");
    QTest::newRow("trailing-semicolon") << empty << QStringLiteral("http://blesmrt") << QStringLiteral(";");
    QTest::newRow("trailing-semicolon-2") << empty << QStringLiteral("http://blesmrt") << QStringLiteral("; foo");
    QTest::newRow("trailing-colon") << empty << QStringLiteral("http://blesmrt") << QStringLiteral(":");
    QTest::newRow("trailing-colon-2") << empty << QStringLiteral("http://blesmrt") << QStringLiteral(": blah");

    QTest::newRow("trailing-sentence-1") << QStringLiteral("meh ") << QStringLiteral("http://blesmrt") << QStringLiteral("?");
    QTest::newRow("trailing-sentence-2") << QStringLiteral("meh ") << QStringLiteral("http://blesmrt") << QStringLiteral("!");
    QTest::newRow("trailing-sentence-3") << QStringLiteral("meh ") << QStringLiteral("http://blesmrt") << QStringLiteral(".");
}

/** @short Test data which should not be recognized as links */
void HtmlFormattingTest::testUnrecognizedLinks()
{
    QFETCH(QString, input);

    QCOMPARE(UiUtils::plainTextToHtml(input, UiUtils::FlowedFormat::PLAIN), input);
}

/** @short Test data for testUnrecognizedLinks */
void HtmlFormattingTest::testUnrecognizedLinks_data()
{
    QTest::addColumn<QString>("input");

    QTest::newRow("basic-ftp") << QStringLiteral("ftp://blesmrt");
    QTest::newRow("at-sign-start") << QStringLiteral("@foo");
    QTest::newRow("at-sign-end") << QStringLiteral("foo@");
    QTest::newRow("at-sign-standalone-1") << QStringLiteral("@");
    QTest::newRow("at-sign-standalone-2") << QStringLiteral(" @ ");
    QTest::newRow("http-standalone") << QStringLiteral("http://");
    QTest::newRow("http-standalone-stuff") << QStringLiteral("http:// foo");
}

void HtmlFormattingTest::testSignatures()
{
    QFETCH(QString, original);
    QFETCH(QString, signature);
    QFETCH(QString, result);

    QTextDocument doc;
    doc.setPlainText(original);
    Composer::Util::replaceSignature(&doc, signature);
    QCOMPARE(doc.toPlainText(), result);
}

void HtmlFormattingTest::testSignatures_data()
{
    QTest::addColumn<QString>("original");
    QTest::addColumn<QString>("signature");
    QTest::addColumn<QString>("result");

    QTest::newRow("empty-all") << QString() << QString() << QString();
    QTest::newRow("empty-signature-1") << QStringLiteral("foo") << QString() << QStringLiteral("foo");
    QTest::newRow("empty-signature-2") << QStringLiteral("foo\n") << QString() << QStringLiteral("foo\n");
    QTest::newRow("empty-signature-3") << QStringLiteral("foo\n-- ") << QString() << QStringLiteral("foo");
    QTest::newRow("empty-signature-4") << QStringLiteral("foo\n-- \n") << QString() << QStringLiteral("foo");
    QTest::newRow("empty-signature-5") << QStringLiteral("foo\n\n-- \n") << QString() << QStringLiteral("foo\n");

    QTest::newRow("no-signature-1") << QStringLiteral("foo") << QStringLiteral("meh") << QStringLiteral("foo\n-- \nmeh");
    QTest::newRow("no-signature-2") << QStringLiteral("foo\n") << QStringLiteral("meh") << QStringLiteral("foo\n\n-- \nmeh");
    QTest::newRow("no-signature-3") << QStringLiteral("foo\n\n") << QStringLiteral("meh") << QStringLiteral("foo\n\n\n-- \nmeh");
    QTest::newRow("no-signature-4") << QStringLiteral("foo\nbar\nbaz") << QStringLiteral("meh") << QStringLiteral("foo\nbar\nbaz\n-- \nmeh");
    QTest::newRow("no-signature-5") << QStringLiteral("foo\n--") << QStringLiteral("meh") << QStringLiteral("foo\n--\n-- \nmeh");

    QTest::newRow("replacement") << QStringLiteral("foo\n-- \njohoho") << QStringLiteral("sig") << QStringLiteral("foo\n-- \nsig");
    QTest::newRow("replacement-of-multiline") << QStringLiteral("foo\n-- \njohoho\nwtf\nbar") << QStringLiteral("sig") << QStringLiteral("foo\n-- \nsig");
}

QTEST_MAIN(HtmlFormattingTest)
