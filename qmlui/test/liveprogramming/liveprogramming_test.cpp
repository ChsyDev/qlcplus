/* SPDX-License-Identifier: Apache-2.0 */
#include <QtTest>
#include "vctestenv.h"
#include "vcxypad.h"
#include "scene.h"
#include "../../fixtureeditor/pdfimporter.h"

class LiveProgrammingTest : public QObject
{
    Q_OBJECT
private slots:
    void extractModesAndCapabilities()
    {
        QString mode;
        auto rows = PdfImporter::parseText("8 channel mode\n1 Pan 0-255 Position\n2 Pan fine 0-255 Fine position\n3 Shutter 0-7 Closed\n8-255 Strobe\n", 4, "text", mode);
        QCOMPARE(rows.size(), 4);
        QCOMPARE(rows[0].toMap()["mode"].toString(), QString("8 channel"));
        QCOMPARE(rows[1].toMap()["fine"].toBool(), true);
        QCOMPARE(rows[3].toMap()["channel"].toInt(), 3);
        QCOMPARE(rows[3].toMap()["low"].toInt(), 8);
        QCOMPARE(rows[3].toMap()["page"].toInt(), 4);
        QVERIFY(!rows[3].toMap()["reviewed"].toBool());
    }
    void noFabricatedRows()
    {
        QString mode;
        QVERIFY(PdfImporter::parseText("Lighting manual\n540 degree pan\nPage 18\n", 1, "OCR", mode).isEmpty());
    }
    void keyboardNotRestoredOnLoad()
    {
        VCTestEnv env;
        VCXYPad pad(env.doc());
        pad.setKeyboardSpeed(.123);
        VCXMLReader reader(vcSaveXML(&pad));
        VCXYPad loaded(env.doc());
        QVERIFY(loaded.loadXML(reader.reader()));
        QCOMPARE(loaded.keyboardSpeed(), qreal(.123));
        QVERIFY(!loaded.keyboardActive());
    }
    void scenePolicyRoundTrip()
    {
        VCTestEnv env;
        Scene scene(env.doc());
        scene.setID(5);
        scene.setNearestPan(true);
        scene.setPanLimits(.2, .7);
        Scene copy(env.doc());
        QVERIFY(copy.copyFrom(&scene));
        QVERIFY(copy.nearestPan());
        VCXMLReader reader(vcSaveXML(&scene));
        Scene loaded(env.doc());
        QVERIFY(loaded.loadXML(reader.reader()));
        QVERIFY(loaded.nearestPan());
    }
};
QTEST_MAIN(LiveProgrammingTest)
#include "liveprogramming_test.moc"
