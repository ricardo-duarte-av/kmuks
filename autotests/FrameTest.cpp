// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Frame.h"

#include <QJsonObject>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace kmuks;

class FrameTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void keepalive()
    {
        bool malformed = true;
        QVERIFY(!decodeFrame("null", &malformed));
        QVERIFY(!malformed);
        QVERIFY(!decodeFrame("   ", &malformed));
        QVERIFY(!malformed);
    }

    void frame()
    {
        const auto frame = decodeFrame(R"({"command":"typing","request_id":-42,"data":{"room_id":"!a:b","user_ids":["@c:d"]}})");
        QVERIFY(frame);
        QCOMPARE(frame->command, u"typing"_s);
        QCOMPARE(frame->requestId, -42);
        QCOMPARE(frame->data.toObject().value(u"room_id"_s).toString(), u"!a:b"_s);
    }

    void scalarData()
    {
        const auto frame = decodeFrame(R"({"command":"image_auth_token","data":"abc"})");
        QVERIFY(frame);
        QCOMPARE(frame->requestId, 0);
        QCOMPARE(frame->data.toString(), u"abc"_s);
    }

    void keyOrderDoesNotMatter()
    {
        const auto frame = decodeFrame(R"({"data":{},"request_id":-1,"command":"init_complete"})");
        QVERIFY(frame);
        QCOMPARE(frame->command, u"init_complete"_s);
    }

    void malformed()
    {
        bool malformed = false;
        QVERIFY(!decodeFrame("{not json", &malformed));
        QVERIFY(malformed);
        QVERIFY(!decodeFrame(R"({"data":1})", &malformed));
        QVERIFY(malformed);
    }
};

QTEST_GUILESS_MAIN(FrameTest)
#include "FrameTest.moc"
