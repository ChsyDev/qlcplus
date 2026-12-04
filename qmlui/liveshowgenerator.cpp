/* QLC+ live programming. SPDX-License-Identifier: Apache-2.0 */
#include "liveshowgenerator.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QXmlStreamWriter>
#include <QSet>
#include <QtMath>
#include <memory>
#include "doc.h"
#include "fixture.h"
#include "fixturegroup.h"
#include "qlcchannel.h"
#include "qlccapability.h"
#include "qlcfixturemode.h"
#include "qlcpalette.h"
#include "scene.h"
#include "chaser.h"
#include "chaserstep.h"
#include "efx.h"
#include "efxfixture.h"
#include "functionmanager.h"
#include "tardis.h"
#include "virtualconsole/virtualconsole.h"
#include "virtualconsole/vcpage.h"
#include "virtualconsole/vcframe.h"
#include "virtualconsole/vcbutton.h"
#include "virtualconsole/vcslider.h"
#include "virtualconsole/vcspeeddial.h"
#include "virtualconsole/vcxypad.h"

LiveShowGenerator::LiveShowGenerator(Doc *doc, FunctionManager *functions, VirtualConsole *console, QObject *parent)
    : QObject(parent), m_doc(doc), m_functions(functions), m_console(console)
{
    connect(doc, &Doc::loaded, this, &LiveShowGenerator::refresh);
}
LiveShowGenerator::~LiveShowGenerator() { clearDraft(); }
void LiveShowGenerator::clearDraft()
{
    for (const Entry &entry : m_entries) delete entry.function;
    m_entries.clear();
    m_draft.clear();
}
void LiveShowGenerator::cancel() { clearDraft(); m_status = tr("Draft discarded. Project unchanged."); emit changed(); }
void LiveShowGenerator::refresh() { clearDraft(); emit changed(); }

QVariantList LiveShowGenerator::groups() const
{
    QVariantList result;
    for (FixtureGroup *group : m_doc->fixtureGroups())
        result.append(QVariantMap{{"id", group->id()}, {"name", group->name()}, {"heads", group->headList().size()}});
    return result;
}
QByteArray LiveShowGenerator::xml(Function *function) const
{
    QByteArray data;
    QXmlStreamWriter writer(&data);
    function->saveXML(&writer);
    return data;
}
QString LiveShowGenerator::fingerprint(Function *function) const
{
    QString data = QString::fromUtf8(xml(function));
    data.remove(QRegularExpression(" Live(?:Key|Baseline|Recipe|Locked)=\"[^\"]*\""));
    return QString::fromLatin1(QCryptographicHash::hash(data.toUtf8(), QCryptographicHash::Sha256).toHex());
}
QByteArray LiveShowGenerator::rigFingerprint() const
{
    QByteArray data;
    QXmlStreamWriter writer(&data);
    writer.writeStartElement("Rig");
    for (Fixture *fixture : m_doc->fixtures()) fixture->saveXML(&writer);
    for (FixtureGroup *group : m_doc->fixtureGroups()) group->saveXML(&writer);
    writer.writeEndElement();
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256);
}
QVariantMap LiveShowGenerator::savedRecipe(QString id) const
{
    for (Function *function : m_doc->functions())
        if (function->uiStateValue("LiveKey").toString().startsWith(id + "/"))
            return QJsonDocument::fromJson(QByteArray::fromBase64(function->uiStateValue("LiveRecipe").toByteArray())).object().toVariantMap();
    return {};
}
void LiveShowGenerator::setLocked(quint32 id, bool locked)
{
    Function *function = m_doc->function(id);
    if (!function || function->uiStateValue("LiveKey").toString().isEmpty()) return;
    const QByteArray before = xml(function);
    function->setUiStateValue("LiveLocked", locked ? "1" : "0");
    Tardis::instance()->enqueueAction(Tardis::FunctionSetData, id, before, xml(function));
    m_doc->setModified();
    clearDraft();
    emit changed();
}

bool LiveShowGenerator::preview(QVariantMap recipe)
{
    clearDraft();
    m_recipe = recipe;
    auto fail = [&](const QString &message) { clearDraft(); m_status = message; emit changed(); return false; };
    const QString recipeId = recipe.value("id").toString().trimmed();
    const int bpm = recipe.value("bpm", 120).toInt();
    const double panLow = recipe.value("panLow", 0.2).toDouble();
    const double panHigh = recipe.value("panHigh", 0.8).toDouble();
    const double tiltLow = recipe.value("tiltLow", 0.25).toDouble();
    const double tiltHigh = recipe.value("tiltHigh", 0.75).toDouble();
    if (!QRegularExpression("^[A-Za-z0-9 _-]{1,48}$").match(recipeId).hasMatch())
        return fail(tr("Use a recipe name of 1–48 letters, numbers, spaces, hyphens or underscores."));
    if (bpm < 20 || bpm > 300 || !qIsFinite(panLow) || !qIsFinite(panHigh) ||
        !qIsFinite(tiltLow) || !qIsFinite(tiltHigh) || panLow < 0 || panHigh > 1 ||
        tiltLow < 0 || tiltHigh > 1 || panLow >= panHigh || tiltLow >= tiltHigh)
        return fail(tr("Check BPM (20–300) and ordered movement ranges within 0–100%."));
    const int ceiling = qBound(0, recipe.value("intensity", 200).toInt(), 255);
    const int cycle = 240000 / bpm; // four-beat movement cycle
    const int fade = qBound(0, recipe.value("fade", 500).toInt(), 10000);
    const QStringList families = recipe.value("families").toStringList();
    const QVariantList selected = recipe.value("groups").toList();
    if (selected.isEmpty() || families.isEmpty()) return fail(tr("Select fixture groups and at least one family."));
    QList<QColor> colors;
    for (const QString &item : recipe.value("colors", "#9c27ff,#ff308c,#19d9ff").toString().split(','))
    {
        QColor color(item.trimmed());
        if (!color.isValid()) return fail(tr("Invalid palette colour: %1").arg(item));
        colors.append(color);
    }
    if (colors.isEmpty() || colors.size() > 16) return fail(tr("Choose 1–16 palette colours."));
    if (qCeil(panLow * 255) > qFloor(panHigh * 255) || qCeil(tiltLow * 255) > qFloor(tiltHigh * 255))
        return fail(tr("Movement ranges must contain at least one full DMX step."));

    QMap<QString, Function *> previous;
    for (Function *function : m_doc->functions())
    {
        const QString key = function->uiStateValue("LiveKey").toString();
        if (!key.isEmpty())
        {
            if (previous.contains(key)) return fail(tr("Duplicate generated identities found. Resolve them before regeneration."));
            previous.insert(key, function);
        }
    }
    quint32 nextId = m_doc->nextFunctionID();
    QSet<quint32> reserved;
    auto stage = [&](Function *function, quint32 groupId, const QString &family, const QString &token) -> quint32
    {
        const QString key = recipeId + "/" + QString::number(groupId) + "/" + family + "/" + token;
        Function *old = previous.value(key);
        if (old) function->setID(old->id());
        else
        {
            while (m_doc->function(nextId) || reserved.contains(nextId) || nextId == Function::invalidId()) ++nextId;
            function->setID(nextId);
            reserved.insert(nextId++);
        }
        function->setPath("Live Shows/" + recipeId + "/" + family);
        function->setUiStateValue("LiveKey", key);
        function->setUiStateValue("LiveRecipe", QString::fromLatin1(QJsonDocument::fromVariant(recipe).toJson(QJsonDocument::Compact).toBase64()));
        bool skip = false;
        QString action = tr("Create");
        if (old)
        {
            const bool edited = old->uiStateValue("LiveBaseline").toString() != fingerprint(old);
            skip = edited || old->uiStateValue("LiveLocked").toString() == "1" || old->isRunning();
            action = skip ? tr("Keep: edited, locked or running") : tr("Update");
            if (old->type() != function->type()) { skip = true; action = tr("Keep: type changed"); }
        }
        m_entries.append({function, key, family, old ? fingerprint(old) : QString(), skip, old != nullptr});
        m_draft.append(QVariantMap{{"name", function->name()}, {"action", action}, {"id", function->id()},
                                  {"locked", old && old->uiStateValue("LiveLocked").toString() == "1"}});
        return function->id();
    };
    QSet<quint32> seenGroups;
    for (const QVariant &groupValue : selected)
    {
        const quint32 groupId = groupValue.toUInt();
        if (seenGroups.contains(groupId)) continue;
        seenGroups.insert(groupId);
        FixtureGroup *group = m_doc->fixtureGroup(groupId);
        if (!group) return fail(tr("A selected group no longer exists."));
        const QList<GroupHead> heads = group->headList();
        if (heads.isEmpty()) continue;
        QList<quint32> fixtures = group->fixtureList();
        if (families.contains("gobo") || families.contains("shutter"))
        {
            for (quint32 id : fixtures)
            {
                Fixture *fixture = m_doc->fixture(id);
                if (!fixture) continue;
                for (quint32 ch = 0; ch < fixture->channels(); ++ch)
                {
                    const QLCChannel *channel = fixture->channel(ch);
                    if (!channel || channel->controlByte() != QLCChannel::MSB) continue;
                    int count = 0;
                    for (const QLCCapability *capability : channel->capabilities())
                    {
                        const bool gobo = families.contains("gobo") && channel->group() == QLCChannel::Gobo && capability->preset() == QLCCapability::GoboMacro;
                        const bool shutter = families.contains("shutter") && channel->group() == QLCChannel::Shutter &&
                            (capability->preset() == QLCCapability::ShutterOpen || capability->preset() == QLCCapability::StrobeSlowToFast || capability->preset() == QLCCapability::StrobeFastToSlow);
                        if (!gobo && !shutter) continue;
                        auto scene = new Scene(m_doc);
                        scene->setName(fixture->name() + " " + capability->name());
                        // Each fixture gets its own capability mapping: mixed
                        // models must never inherit the first head's DMX slots.
                        int value = (capability->min() + capability->max()) / 2;
                        if (shutter && capability->preset() == QLCCapability::StrobeSlowToFast) value = capability->min();
                        if (shutter && capability->preset() == QLCCapability::StrobeFastToSlow) value = capability->max();
                        scene->setValue(SceneValue(id, ch, value));
                        stage(scene, groupId, gobo ? "gobo" : "shutter", QString("%1-%2-%3").arg(id).arg(ch).arg(capability->min()));
                        if (++count >= 16) break;
                    }
                }
            }
        }
        if (families.contains("colour"))
        {
            QList<quint32> colorScenes;
            for (int i = 0; i < colors.size(); ++i)
            {
                auto scene = new Scene(m_doc);
                scene->setName(group->name() + " colour " + QString::number(i + 1));
                scene->setFadeInSpeed(fade);
                QLCPalette palette(QLCPalette::Color);
                palette.setValue(QLCPalette::colorToString(colors[i], QColor()));
                for (const SceneValue &value : palette.valuesFromFixtures(m_doc, fixtures)) scene->setValue(value);
                if (scene->values().isEmpty()) { delete scene; continue; }
                colorScenes.append(stage(scene, groupId, "colour", QString::number(i)));
            }
            if (colorScenes.size() > 1)
            {
                auto chaser = new Chaser(m_doc);
                chaser->setName(group->name() + " colour chase");
                chaser->setFadeInMode(Chaser::Common);
                chaser->setDurationMode(Chaser::Common);
                chaser->setFadeOutMode(Chaser::Common);
                chaser->setFadeInSpeed(qMin(fade, 60000 / bpm));
                chaser->setDuration(60000 / bpm);
                for (quint32 id : colorScenes) chaser->addStep(ChaserStep(id));
                stage(chaser, groupId, "colour", "chase");
            }
            if (colorScenes.isEmpty()) m_draft.append(QVariantMap{{"name", group->name()}, {"action", tr("No usable colour mapping; colour skipped")}});
        }
        if (families.contains("intensity"))
        {
            QList<quint32> stepIds;
            for (int step = 0; step < 2; ++step)
            {
                auto scene = new Scene(m_doc);
                scene->setName(group->name() + (step ? " intensity B" : " intensity A"));
                for (int h = 0; h < heads.size(); ++h)
                {
                    Fixture *fixture = m_doc->fixture(heads[h].fxi);
                    if (!fixture || heads[h].head >= fixture->heads()) continue;
                    const quint32 channel = fixture->channelNumber(QLCChannel::Intensity, QLCChannel::MSB, heads[h].head);
                    if (channel != QLCChannel::invalid())
                    {
                        const int level = h % 2 == step ? ceiling : 0;
                        scene->setValue(SceneValue(fixture->id(), channel, level));
                        const quint32 fine = fixture->channelNumber(QLCChannel::Intensity, QLCChannel::LSB, heads[h].head);
                        if (fine != QLCChannel::invalid()) scene->setValue(SceneValue(fixture->id(), fine, level));
                    }
                }
                if (scene->values().isEmpty()) { delete scene; continue; }
                stepIds.append(stage(scene, groupId, "intensity", QString::number(step)));
            }
            if (stepIds.size() == 2)
            {
                auto chase = new Chaser(m_doc);
                chase->setName(group->name() + " alternating intensity");
                chase->setFadeInMode(Chaser::Common);
                chase->setFadeOutMode(Chaser::Common);
                chase->setDurationMode(Chaser::Common);
                chase->setFadeInSpeed(qMin(fade, 60000 / bpm));
                chase->setFadeOutSpeed(qMin(fade, 60000 / bpm));
                chase->setDuration(60000 / bpm);
                for (quint32 id : stepIds) chase->addStep(ChaserStep(id));
                stage(chase, groupId, "intensity", "chase");
            }
        }
        if (families.contains("movement"))
        {
            for (int pattern = 0; pattern < 3; ++pattern)
            {
                auto effect = new EFX(m_doc);
                effect->setName(group->name() + QStringList{" circle", " figure eight", " sweep"}[pattern]);
                effect->setAlgorithm(pattern == 0 ? EFX::Circle : pattern == 1 ? EFX::Eight : EFX::Line);
                effect->setXOffset(qRound((panLow + panHigh) * 127.5));
                effect->setYOffset(qRound((tiltLow + tiltHigh) * 127.5));
                effect->setWidth(2 * qMin(effect->xOffset() - qCeil(panLow * 255), qFloor(panHigh * 255) - effect->xOffset()));
                effect->setHeight(pattern == 2 ? 0 : 2 * qMin(effect->yOffset() - qCeil(tiltLow * 255), qFloor(tiltHigh * 255) - effect->yOffset()));
                effect->setDuration(cycle);
                for (int h = 0; h < heads.size(); ++h)
                {
                    Fixture *fixture = m_doc->fixture(heads[h].fxi);
                    if (!fixture || !fixture->fixtureMode() || heads[h].head >= fixture->heads()) continue;
                    if (fixture->channelNumber(QLCChannel::Pan, QLCChannel::MSB, heads[h].head) == QLCChannel::invalid() ||
                        fixture->channelNumber(QLCChannel::Tilt, QLCChannel::MSB, heads[h].head) == QLCChannel::invalid()) continue;
                    auto head = new EFXFixture(effect);
                    head->setHead(heads[h]);
                    head->setStartOffset((h * 360 / heads.size() + recipe.value("seed", 0).toInt()) % 360);
                    effect->addFixture(head);
                }
                if (effect->fixtures().isEmpty()) { delete effect; continue; }
                stage(effect, groupId, "movement", QString::number(pattern));
            }
            auto position = new Scene(m_doc);
            position->setName(group->name() + " centre travel");
            position->setNearestPan(true);
            position->setPanLimits(panLow, panHigh);
            position->setFadeInSpeed(fade);
            for (const GroupHead &head : heads)
            {
                Fixture *fixture = m_doc->fixture(head.fxi);
                if (!fixture || head.head >= fixture->heads()) continue;
                for (int axis = 0; axis < 2; ++axis)
                {
                    const auto type = axis == 0 ? QLCChannel::Pan : QLCChannel::Tilt;
                    const quint32 coarse = fixture->channelNumber(type, QLCChannel::MSB, head.head);
                    const quint32 fine = fixture->channelNumber(type, QLCChannel::LSB, head.head);
                    if (coarse == QLCChannel::invalid()) continue;
                    const double norm = axis == 0 ? (panLow + panHigh) / 2 : (tiltLow + tiltHigh) / 2;
                    const int value = qRound(norm * (fine == QLCChannel::invalid() ? 255 : 65535));
                    position->setValue(SceneValue(head.fxi, coarse, fine == QLCChannel::invalid() ? value : value >> 8));
                    if (fine != QLCChannel::invalid()) position->setValue(SceneValue(head.fxi, fine, value & 255));
                }
            }
            if (!position->values().isEmpty()) stage(position, groupId, "movement", "centre"); else delete position;
        }
    }
    if (m_entries.isEmpty()) return fail(tr("No supported effects for these fixtures and selected families."));
    m_rig = rigFingerprint();
    m_status = tr("Draft ready. No output sent. Apply adds or updates the listed functions; edited/locked/running functions are preserved.");
    emit changed();
    return true;
}

bool LiveShowGenerator::apply(bool createConsole)
{
    if (m_entries.isEmpty()) return false;
    auto fail = [&](QString text) { m_status = text; emit changed(); return false; };
    if (m_doc->mode() != Doc::Design) return fail(tr("Switch to Design mode before applying generated content."));
    if (m_rig != rigFingerprint()) return fail(tr("The rig changed. Preview again before applying."));
    for (const Entry &entry : m_entries)
    {
        Function *old = m_doc->function(entry.function->id());
        if (entry.existing && (!old || fingerprint(old) != entry.before || (old->isRunning() && !entry.skip)))
            return fail(tr("A target changed or is running. Preview again."));
        if (!entry.existing && old) return fail(tr("A function ID was allocated elsewhere. Preview again."));
    }
    TardisGroup undoGroup;
    // Reserve new objects before touching existing content. No history is
    // emitted until every insertion succeeds.
    QList<quint32> added;
    const bool wasModified = m_doc->isModified();
    for (Entry &entry : m_entries)
    {
        if (entry.existing || entry.skip) continue;
        const quint32 id = entry.function->id();
        entry.function->setUiStateValue("LiveBaseline", fingerprint(entry.function));
        if (!m_doc->addFunction(entry.function, id))
        {
            for (Entry &rollback : m_entries)
                if (rollback.function && added.contains(rollback.function->id())) rollback.function = nullptr;
            for (quint32 created : added) m_doc->deleteFunction(created);
            if (!wasModified) m_doc->resetModified();
            clearDraft();
            return fail(tr("Generation could not commit. New objects were rolled back; preview again."));
        }
        added.append(id);
    }
    QList<Function *> committed;
    for (Entry &entry : m_entries)
    {
        Function *old = m_doc->function(entry.function->id());
        if (entry.skip) { if (old) committed.append(old); continue; }
        Function *result = entry.function;
        if (entry.existing)
        {
            const QByteArray before = xml(old);
            old->copyFrom(result);
            old->setUiStateValue("LiveBaseline", fingerprint(old));
            Tardis::instance()->enqueueAction(Tardis::FunctionSetData, old->id(), before, xml(old));
            result = old;
        }
        else
        {
            const quint32 id = result->id();
            result->setUiStateValue("LiveBaseline", fingerprint(result));
            entry.function = nullptr;
            Tardis::instance()->enqueueAction(Tardis::FunctionCreate, id, QVariant(), xml(result));
        }
        committed.append(result);
    }
    if (createConsole) buildConsole(committed);
    if (m_functions) m_functions->updateFunctionsTree();
    m_doc->setModified();
    clearDraft();
    m_status = tr("Generated content applied. Save your project to keep it. Nothing was started.");
    emit changed();
    return true;
}

void LiveShowGenerator::buildConsole(const QList<Function *> &functions)
{
    const QString title = "Live: " + m_recipe.value("id").toString();
    // Existing control layouts are preserved, including their manual edits.
    for (int p = 0; p < m_console->pagesCount(); ++p)
        if (m_console->page(p)->property("LiveRecipeId").toString() == m_recipe.value("id").toString()) return;
    struct RecordingScope
    {
        Tardis *history = Tardis::instance();
        bool previous = history->setRecordingSuppressed(true);
        ~RecordingScope() { history->setRecordingSuppressed(previous); }
    };
    VCPage *page = nullptr;
    {
    RecordingScope recordingScope;
    const int pageIndex = m_console->pagesCount();
    m_console->addPage(pageIndex);
    page = m_console->page(pageIndex);
    if (!page) return;
    page->setCaption(title);
    page->setProperty("LiveRecipeId", m_recipe.value("id"));
    VCFrame *frame = qobject_cast<VCFrame *>(page->addWidget(nullptr, "Frame", QPoint(10, 10)));
    if (!frame) return;
    frame->setCaption(title);
    frame->setGeometry(QRectF(10, 10, 1100, 850));
    auto stop = qobject_cast<VCButton *>(frame->addWidget(nullptr, "Button", QPoint(860, 0)));
    if (stop)
    {
        stop->setCaption(tr("Stop this show"));
        stop->setGeometry(QRectF(860, 0, 200, 28));
        stop->setProperty("LiveRecipeId", m_recipe.value("id"));
        stop->setActionType(VCButton::StopRecipe);
    }
    int index = 0;
    QList<quint32> movements;
    for (Function *function : functions)
    {
        const QString family = function->path(true).section('/', -1);
        VCButton *button = qobject_cast<VCButton *>(frame->addWidget(nullptr, "Button", QPoint(10 + (index % 6) * 170, 30 + (index / 6) * 65)));
        if (button)
        {
            button->setGeometry(QRectF(10 + (index % 6) * 170, 30 + (index / 6) * 65, 165, 60));
            button->setCaption(function->name());
            button->setFunctionID(function->id());
        }
        if (family == "movement") movements.append(function->id());
        ++index;
    }
    const int top = 50 + ((index + 5) / 6) * 65;
    frame->setGeometry(QRectF(10, 10, 1100, qMax(850, top + 330)));
    if (stop) stop->setGeometry(QRectF(530, top + 240, 160, 50));
    auto pad = qobject_cast<VCXYPad *>(frame->addWidget(nullptr, "XYPad", QPoint(10, top)));
    if (pad)
    {
        pad->setCaption(tr("Live movement"));
        pad->setGeometry(QRectF(10, top, 500, 300));
        for (const QVariant &id : m_recipe.value("groups").toList())
        {
            FixtureGroup *group = m_doc->fixtureGroup(id.toUInt());
            if (!group) continue;
            for (const GroupHead &head : group->headList()) pad->addHead(head.fxi, head.head);
        }
        pad->setHorizontalRange(QPointF(m_recipe.value("panLow", .2).toDouble() * 255, m_recipe.value("panHigh", .8).toDouble() * 255));
        pad->setVerticalRange(QPointF(m_recipe.value("tiltLow", .25).toDouble() * 255, m_recipe.value("tiltHigh", .75).toDouble() * 255));
        for (quint32 id : movements) pad->addFunctionPreset(id);
    }
    auto speed = qobject_cast<VCSpeedDial *>(frame->addWidget(nullptr, "Speed", QPoint(530, top)));
    if (speed)
    {
        speed->setCaption(tr("Effect timing"));
        for (Function *function : functions)
            if (function->type() == Function::EFXType || function->type() == Function::ChaserType)
                speed->addFunction(function->id());
    }
    // Adjust sliders expose native live attributes rather than editing channel data.
    int sliderIndex = 0;
    for (Function *function : functions)
    {
        if (function->type() != Function::EFXType) continue;
        for (int attribute : {int(EFX::Width), int(EFX::Height)})
        {
            auto slider = qobject_cast<VCSlider *>(frame->addWidget(nullptr, "Slider", QPoint(700 + sliderIndex * 90, top)));
            if (!slider) continue;
            slider->setCaption(function->name() + (attribute == EFX::Width ? " width" : " height"));
            slider->setGeometry(QRectF(700 + sliderIndex * 90, top, 85, 230));
            slider->setSliderMode(VCSlider::Adjust);
            slider->setControlledFunction(function->id());
            slider->setControlledAttribute(attribute);
            slider->setRangeLowLimit(0);
            slider->setRangeHighLimit(attribute == EFX::Width ?
                (m_recipe.value("panHigh", .8).toDouble() - m_recipe.value("panLow", .2).toDouble()) * 255 :
                (m_recipe.value("tiltHigh", .75).toDouble() - m_recipe.value("tiltLow", .25).toDouble()) * 255);
            ++sliderIndex;
        }
        break;
    }
    } // record the fully configured page, including metadata and child widgets
    const QByteArray pageData = Tardis::instance()->actionToByteArray(Tardis::VCPageCreate, page->id());
    Tardis::instance()->enqueueAction(Tardis::VCPageCreate, page->id(), pageData, pageData);
}
