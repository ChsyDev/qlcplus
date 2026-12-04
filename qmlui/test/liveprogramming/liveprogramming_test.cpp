/* SPDX-License-Identifier: Apache-2.0 */
#include <QtTest>
#include "vctestenv.h"
#include "vcxypad.h"
#include "vcpage.h"
#include "vcbutton.h"
#include "scene.h"
#include "genericfader.h"
#include "universe.h"
#include "grandmaster.h"
#include "fixture.h"
#include "qlcfixturedef.h"
#include "qlcfixturemode.h"
#include "qlcchannel.h"
#include "fixturegroup.h"
#include "functionmanager.h"
#include "../../liveshowgenerator.h"
#include "../../fixtureeditor/pdfimporter.h"

// Application-only hooks; this unit runs the generator against a real Doc.
void FunctionManager::updateFunctionsTree() {}
void Tardis::beginGroup() {}
void Tardis::endGroup() {}

class LiveProgrammingTest : public QObject
{
    Q_OBJECT
private slots:
    void generationPreservesEditsAndIdentity()
    {
        QLCFixtureDef definition;
        auto channel = new QLCChannel;
        channel->setPreset(QLCChannel::IntensityDimmer);
        definition.addChannel(channel);
        auto mode = new QLCFixtureMode(&definition);
        mode->setName("Dimmer"); mode->insertChannel(channel, 0); definition.addMode(mode);
        VCTestEnv env;
        auto fixture = new Fixture(env.doc());
        fixture->setName("Test dimmer"); fixture->setFixtureDefinition(&definition, mode);
        QVERIFY(env.doc()->addFixture(fixture));
        auto group = new FixtureGroup(env.doc());
        group->setName("Test group"); QVERIFY(env.doc()->addFixtureGroup(group));
        QVERIFY(group->assignFixture(fixture->id()));
        LiveShowGenerator generator(env.doc(), nullptr, env.vc());
        QVariantMap recipe{{"id", "Test"}, {"groups", QVariantList{group->id()}},
                           {"families", QStringList{"intensity"}}, {"bpm", 120}};
        QVERIFY(generator.preview(recipe));
        QVERIFY(env.doc()->functions().isEmpty()); // preview is isolated
        const int pages = env.vc()->pagesCount();
        QVERIFY(generator.apply(true));
        QCOMPARE(env.vc()->pagesCount(), pages + 1);
        VCPage *page = env.vc()->page(pages);
        QCOMPARE(page->property("LiveRecipeId").toString(), QString("Test"));
        const auto buttons = page->findChildren<VCButton *>();
        QCOMPARE(buttons.size(), 4);
        bool scopedStop = false;
        for (VCButton *button : buttons)
            if (button->actionType() == VCButton::StopRecipe)
            {
                scopedStop = true;
                QCOMPARE(button->property("LiveRecipeId").toString(), QString("Test"));
            }
        QVERIFY(scopedStop);
        const QByteArray pageSnapshot = Tardis::instance()->actionToByteArray(Tardis::VCPageCreate, page->id());
        QVERIFY(pageSnapshot.contains("StopRecipe"));
        QVERIFY(pageSnapshot.contains("LiveRecipeId"));
        const int count = env.doc()->functions().size();
        QCOMPARE(count, 3);
        Scene *manual = nullptr;
        for (Function *function : env.doc()->functions())
            if ((manual = qobject_cast<Scene *>(function))) break;
        QVERIFY(manual);
        const quint32 originalId = manual->id();
        manual->setName("Manually edited");
        QVERIFY(generator.preview(recipe));
        QVERIFY(generator.apply(false));
        QCOMPARE(env.doc()->functions().size(), count);
        QVERIFY(generator.preview(recipe));
        QVERIFY(generator.apply(true));
        QCOMPARE(env.vc()->pagesCount(), pages + 1);
        QCOMPARE(env.doc()->function(originalId)->name(), QString("Manually edited"));
        QVERIFY(generator.preview(recipe));
        fixture->setAddress(25);
        QVERIFY(!generator.apply(false)); // stale rig cannot be committed
        QCOMPARE(env.doc()->functions().size(), count);
    }
    void releaseFollowsCurrentUnderlyingTarget()
    {
        GrandMaster grandMaster;
        Universe universe(0, &grandMaster);
        GenericFader fader;
        universe.write(0, 0, true); universe.write(7, 0, true);
        fader.returnMovementToPlayback({{0, 7, 1.0, 0.0, 1.0}}, 100);
        fader.write(&universe, 50);
        const int halfway = universe.preGMValue(0) * 256 + universe.preGMValue(7);
        QVERIFY(qAbs(halfway - 32768) <= 1);
        universe.write(0, 64, true); universe.write(7, 0, true);
        fader.write(&universe, 50);
        QCOMPARE(universe.preGMValue(0), uchar(64));
        QCOMPARE(universe.preGMValue(7), uchar(0));
        QVERIFY(fader.deleteRequested());
    }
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
        VCXMLReader reader(vcSaveXML(static_cast<const VCWidget *>(&pad)));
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
