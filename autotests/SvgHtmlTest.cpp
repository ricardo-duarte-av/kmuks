// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/SvgHtml.h"

#include <QBuffer>
#include <QImageReader>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace kmuks;

namespace
{
// A user box as people make them: an HTML table in a foreignObject, nothing Qt SVG draws.
// (No "//" inside a raw string: moc would take it for a comment.)
const QByteArray UserBox = R"(<svg xmlns="http:&#47;&#47;www.w3.org/2000/svg" width="200" height="40">
  <foreignObject width="100%" height="100%">
    <div xmlns="http:&#47;&#47;www.w3.org/1999/xhtml"><style type="text/css">.id { width: 40px; font-weight: bold; }</style>
      <table style="border-collapse: collapse;" cellspacing="0" cellpadding="0" width="200">
        <tr><td class="id" style="background-color: rgb(255, 0, 0);" height="40">!</td>
            <td style="background-color: rgb(0, 0, 255);">This box <b>is a test.</b></td></tr>
      </table>
      <img src="file:&#47;&#47;&#47;etc/hostname"/>
    </div>
  </foreignObject>
</svg>)";

QImage readSvg(const QByteArray &bytes)
{
    QBuffer buffer;
    buffer.setData(bytes);
    QImageReader reader(&buffer);
    return reader.read();
}
}

class SvgHtmlTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void userBox()
    {
        const QImage svg = readSvg(UserBox);
        if (svg.isNull()) {
            QSKIP("No SVG image plugin");
        }
        // Qt SVG alone draws nothing of it.
        QVERIFY(isBlankImage(svg));
        const QImage drawn = drawSvgForeignObjects(UserBox, svg);
        QCOMPARE(drawn.size(), QSize(200, 40));
        QVERIFY(!isBlankImage(drawn));
        // The table's cells, in their colours (Qt's rich text keeps rows as tall as their text).
        const QColor left = drawn.pixelColor(30, 5);
        const QColor right = drawn.pixelColor(190, 5);
        QVERIFY2(left.red() > 200 && left.blue() < 60, qPrintable(left.name()));
        QVERIFY2(right.blue() > 200 && right.red() < 60, qPrintable(right.name()));
    }

    void scaled()
    {
        const QImage half = readSvg(UserBox).scaled(100, 20);
        if (half.isNull()) {
            QSKIP("No SVG image plugin");
        }
        // Drawn at half size (a smaller picture asked for): the HTML too.
        QImage blank(100, 20, QImage::Format_ARGB32_Premultiplied);
        blank.fill(Qt::transparent);
        const QImage drawn = drawSvgForeignObjects(UserBox, blank);
        QVERIFY2(drawn.pixelColor(15, 2).red() > 200, qPrintable(drawn.pixelColor(15, 2).name()));
        QVERIFY2(drawn.pixelColor(95, 2).blue() > 200, qPrintable(drawn.pixelColor(95, 2).name()));
    }

    void plainSvgUntouched()
    {
        const QByteArray plain = R"(<svg xmlns="http:&#47;&#47;www.w3.org/2000/svg" width="10" height="10"><rect width="10" height="10" fill="green"/></svg>)";
        const QImage svg = readSvg(plain);
        if (svg.isNull()) {
            QSKIP("No SVG image plugin");
        }
        QVERIFY(!isBlankImage(svg));
        QCOMPARE(drawSvgForeignObjects(plain, svg), svg);
    }
};

QTEST_MAIN(SvgHtmlTest)
#include "SvgHtmlTest.moc"
