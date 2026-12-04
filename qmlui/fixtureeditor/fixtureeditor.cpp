/*
  Q Light Controller Plus
  fixtureeditor.cpp

  Copyright (c) Massimo Callegari

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.
*/

#include <QQmlContext>
#include <QQmlEngine>
#include <QSettings>

#include "qlcfixturedef.h"
#include "qlcfixturemode.h"
#include "fixture.h"
#include "doc.h"

#include "avolitesd4parser.h"
#include "fixtureeditor.h"
#include "pdfimporter.h"
#include "qlcchannel.h"
#include "qlccapability.h"
#include <QTemporaryDir>
#include <QRegularExpression>
#include <memory>
#include "physicaledit.h"
#include "channeledit.h"
#include "aliasedit.h"
#include "editorview.h"
#include "modeedit.h"
#include "qlcfile.h"

#define SETTINGS_DEF_WORKINGPATH "defeditor/workingpath"

FixtureEditor::FixtureEditor(QQuickView *view, Doc *doc, QObject *parent)
    : QObject(parent)
    , m_view(view)
    , m_doc(doc)
    , m_lastId(0)
{
    m_view->rootContext()->setContextProperty("fixtureEditor", this);
    m_view->rootContext()->setContextProperty("pdfImporter", new PdfImporter(this));
    qmlRegisterUncreatableType<EditorView>("org.qlcplus.classes", 1, 0, "EditorRef", "Can't create EditorView!");
    qmlRegisterUncreatableType<PhysicalEdit>("org.qlcplus.classes", 1, 0, "PhysicalEdit", "Can't create PhysicalEdit!");
    qmlRegisterUncreatableType<ChannelEdit>("org.qlcplus.classes", 1, 0, "ChannelEdit", "Can't create ChannelEdit!");
    qmlRegisterUncreatableType<ModeEdit>("org.qlcplus.classes", 1, 0, "ModeEdit", "Can't create ModeEdit!");
    qmlRegisterUncreatableType<AliasEdit>("org.qlcplus.classes", 1, 0, "AliasEdit", "Can't create AliasEdit!");

    QSettings settings;
    QVariant dir = settings.value(SETTINGS_DEF_WORKINGPATH);
    if (dir.isValid() == true)
        m_workingPath = dir.toString();
    else
        m_workingPath = userFolder();

    qDebug() << "working path:" << m_workingPath;
    emit workingPathChanged(m_workingPath);
}

FixtureEditor::~FixtureEditor()
{

}

QString FixtureEditor::userFolder() const
{
    return m_doc->fixtureDefCache()->userDefinitionDirectory().absolutePath();
}

QString FixtureEditor::workingPath() const
{
    return m_workingPath;
}

void FixtureEditor::setWorkingPath(QString workingPath)
{
    QString strippedPath = workingPath.replace("file://", "");

    if (m_workingPath == strippedPath)
        return;

    m_workingPath = strippedPath;
    qDebug() << "Setting new path:" << m_workingPath;

    QSettings settings;
    settings.setValue(SETTINGS_DEF_WORKINGPATH, m_workingPath);

    emit workingPathChanged(workingPath);
}

void FixtureEditor::createDefinition()
{
    QLCFixtureDef *def = new QLCFixtureDef();
    def->setIsUser(true);
    EditorView *editor = new EditorView(m_view, m_lastId, def);
    QQmlEngine::setObjectOwnership(editor, QQmlEngine::CppOwnership);
    m_editors[m_lastId] = editor;
    connect(editor, &EditorView::definitionSaved, this, &FixtureEditor::slotReloadFixture);
    //connect(m_editors[m_lastId], SIGNAL(definitionSaved(QString)),
    //        this, SLOT(slotReloadFixture(QString)));
    m_lastId++;
    emit editorsListChanged();
}

QString FixtureEditor::importPdfDefinition(QVariantList rows, QString manufacturer, QString model,
                                          int panTravel, int tiltTravel)
{
    if (manufacturer.trimmed().isEmpty() || model.trimmed().isEmpty() || rows.isEmpty())
        return tr("Enter manufacturer, model and at least one reviewed channel row.");
    if (rows.size() > 8192 || panTravel < 0 || panTravel > 3600 || tiltTravel < 0 || tiltTravel > 3600)
        return tr("Invalid table size or physical travel.");
    QMap<QString, QMap<int, QList<QVariantMap>>> modes;
    for (const QVariant &item : rows)
    {
        const QVariantMap row = item.toMap();
        bool channelOk = false, lowOk = false, highOk = false;
        const int channel = row.value("channel").toInt(&channelOk);
        const int low = row.value("low").toInt(&lowOk), high = row.value("high").toInt(&highOk);
        const QString mode = row.value("mode").toString().trimmed();
        if (!row.value("reviewed").toBool()) return tr("Every row must be reviewed against its source.");
        if (mode.isEmpty() || mode == "Unidentified mode" || row.value("name").toString().trimmed().isEmpty() ||
            !channelOk || channel < 1 || channel > 512 || !lowOk || !highOk || low < 0 || high > 255 || low > high)
            return tr("Invalid mode, channel or DMX range on page %1.").arg(row.value("page").toInt());
        modes[mode][channel].append(row);
    }
    auto definition = std::make_unique<QLCFixtureDef>();
    definition->setManufacturer(manufacturer.trimmed());
    definition->setModel(model.trimmed());
    definition->setAuthor(tr("Imported from reviewed PDF chart"));
    bool moving = false;
    for (auto modeIt = modes.cbegin(); modeIt != modes.cend(); ++modeIt)
    {
        const auto &channels = modeIt.value();
        if (channels.lastKey() != channels.size()) return tr("Mode %1 has missing channel slots. Add reserved channels explicitly.").arg(modeIt.key());
        const auto declared = QRegularExpression("^(\\d+) channel$").match(modeIt.key());
        if (declared.hasMatch() && declared.captured(1).toInt() != channels.size())
            return tr("Mode %1 does not match its declared channel count.").arg(modeIt.key());
        auto mode = new QLCFixtureMode(definition.get());
        mode->setName(modeIt.key());
        definition->addMode(mode);
        QMap<QLCChannel::Group, int> coarseCounts, fineCounts;
        for (auto channelIt = channels.cbegin(); channelIt != channels.cend(); ++channelIt)
        {
            const QVariantMap first = channelIt.value().first();
            const QString type = first.value("type").toString();
            const QStringList validTypes{"Intensity", "Red", "Green", "Blue", "White", "Amber", "UV", "Cyan", "Magenta", "Yellow", "Pan", "Tilt", "Colour", "Gobo", "Shutter", "Speed", "Prism", "Beam", "Effect", "Maintenance", "Nothing"};
            if (!validTypes.contains(type)) return tr("Unknown channel type: %1.").arg(type);
            auto channel = new QLCChannel();
            channel->setName(modeIt.key() + " " + QString::number(channelIt.key()) + " " + first.value("name").toString());
            channel->setGroup(QLCChannel::stringToGroup(type));
            if (QStringList{"Red", "Green", "Blue", "White", "Amber", "UV", "Cyan", "Magenta", "Yellow"}.contains(type))
            {
                channel->setGroup(QLCChannel::Intensity);
                channel->setColour(QLCChannel::stringToColour(type));
            }
            channel->setControlByte(first.value("fine").toBool() ? QLCChannel::LSB : QLCChannel::MSB);
            definition->addChannel(channel);
            bool used[256] = {};
            for (const QVariantMap &row : channelIt.value())
            {
                if (row.value("type") != first.value("type") || row.value("fine") != first.value("fine") || row.value("name") != first.value("name"))
                    return tr("Channel %1 has conflicting names or roles.").arg(channelIt.key());
                const int low = row.value("low").toInt(), high = row.value("high").toInt();
                for (int value = low; value <= high; ++value)
                {
                    if (used[value]) return tr("Overlapping capabilities in channel %1.").arg(channelIt.key());
                    used[value] = true;
                }
                const QString description = row.value("description").toString();
                channel->addCapability(new QLCCapability(low, high, description.isEmpty() ? row.value("name").toString() : description));
            }
            mode->insertChannel(channel, channelIt.key() - 1);
            if (channel->group() == QLCChannel::Pan || channel->group() == QLCChannel::Tilt)
            {
                moving = true;
                if (channel->controlByte() == QLCChannel::LSB) ++fineCounts[channel->group()];
                else ++coarseCounts[channel->group()];
            }
        }
        for (auto fine = fineCounts.cbegin(); fine != fineCounts.cend(); ++fine)
            if (fine.value() != 1 || coarseCounts.value(fine.key()) != 1)
                return tr("Ambiguous pan/tilt fine-channel pairing. Review multi-head mapping in a manually created definition.");
        QLCPhysical physical = mode->physical();
        if (panTravel > 0) physical.setFocusPanMax(panTravel);
        if (tiltTravel > 0) physical.setFocusTiltMax(tiltTravel);
        mode->setPhysical(physical);
    }
    definition->setType(moving ? QLCFixtureDef::MovingHead : QLCFixtureDef::Other);
    definition->setIsUser(true);
    QTemporaryDir checkDirectory;
    const QString checkPath = checkDirectory.filePath("reviewed.qxf");
    if (definition->saveXML(checkPath) != QFile::NoError) return tr("Cannot validate the generated definition.");
    QLCFixtureDef check;
    if (check.loadXML(checkPath) != QFile::NoError) return tr("QLC+ rejected the generated definition.");
    // New unsaved editor: importing cannot overwrite an installed profile.
    definition->setDefinitionSourceFile(QString());
    EditorView *editor = new EditorView(m_view, m_lastId, definition.release());
    QQmlEngine::setObjectOwnership(editor, QQmlEngine::CppOwnership);
    m_editors[m_lastId++] = editor;
    connect(editor, &EditorView::definitionSaved, this, &FixtureEditor::slotReloadFixture);
    emit editorsListChanged();
    return QString();
}

bool FixtureEditor::loadDefinition(QString fileName)
{
    QLCFixtureDef *def = new QLCFixtureDef();
    QString localFilename = fileName;
    bool result = false;

    if (localFilename.startsWith("file:"))
        localFilename = QUrl(fileName).toLocalFile();

    qDebug() << "Loading definition:" << localFilename;

    if (localFilename.endsWith("qxf", Qt::CaseInsensitive))
    {
        QFile::FileError error = def->loadXML(localFilename);
        if (error == QFile::NoError)
            result = true;
    }
    else if (localFilename.endsWith(KExtAvolitesFixture, Qt::CaseInsensitive))
    {
        AvolitesD4Parser parser;
        result = parser.loadXML(localFilename, def);
    }
    if (result == false)
    {

        delete def;
        return false;
    }

    def->setDefinitionSourceFile(localFilename);
    def->setIsUser(true);
    EditorView *editor = new EditorView(m_view, m_lastId, def);
    m_editors[m_lastId] = editor;
    QQmlEngine::setObjectOwnership(editor, QQmlEngine::CppOwnership);
    connect(editor, &EditorView::definitionSaved, this, &FixtureEditor::slotReloadFixture);
    m_lastId++;
    emit editorsListChanged();
    return true;
}

bool FixtureEditor::editDefinition(QString manufacturer, QString model)
{
    QLCFixtureDef *def = m_doc->fixtureDefCache()->fixtureDef(manufacturer, model);

    if (def == nullptr)
        return false;

    EditorView *editor = new EditorView(m_view, m_lastId, def);
    QQmlEngine::setObjectOwnership(editor, QQmlEngine::CppOwnership);
    m_editors[m_lastId] = editor;
    connect(editor, &EditorView::definitionSaved, this, &FixtureEditor::slotReloadFixture);
    m_lastId++;
    emit editorsListChanged();
    return true;
}

QVariantList FixtureEditor::editorsList() const
{
    QVariantList list;

    QMap<int, EditorView*>::const_iterator i = m_editors.constBegin();
    while (i != m_editors.constEnd())
    {
        QVariantMap eMap;
        eMap.insert("id", i.key());
        eMap.insert("cRef", QVariant::fromValue(i.value()));
        list.append(eMap);
        ++i;
    }

    return list;
}

void FixtureEditor::deleteEditor(int id)
{
    if (m_editors.contains(id) == false)
    {
        qWarning() << "No definition editor found with ID" << id;
        return;
    }

    EditorView *editor = m_editors.take(id);

    // reload fixture definition from disk
    QLCFixtureDef *def = editor->fixtureDefinition();
    if (def != nullptr)
    {
        QString manufacturer = def->manufacturer();
        QString model = def->model();
        QMap<quint32, QString> fixturesToModeNames = collectFixturesForDefinition(manufacturer, model);
        if (m_doc->fixtureDefCache()->reloadFixtureDef(def))
            applyDefinitionToFixtures(manufacturer, model, fixturesToModeNames);
    }

    delete editor;
    emit editorsListChanged();
}

void FixtureEditor::slotReloadFixture(QLCFixtureDef *def)
{
    if (def == nullptr)
        return;

    QString manufacturer = def->manufacturer();
    QString model = def->model();
    QMap<quint32, QString> fixturesToModeNames = collectFixturesForDefinition(manufacturer, model);
    if (m_doc->fixtureDefCache()->reloadOrAddFixtureDef(def))
        applyDefinitionToFixtures(manufacturer, model, fixturesToModeNames);
}

QMap<quint32, QString> FixtureEditor::collectFixturesForDefinition(const QString &manufacturer, const QString &model) const
{
    QMap<quint32, QString> fixturesToModeNames;

    for (Fixture *fixture : m_doc->fixtures())
    {
        if (fixture == nullptr || fixture->fixtureDef() == nullptr || fixture->fixtureMode() == nullptr)
            continue;

        if (fixture->fixtureDef()->manufacturer() == manufacturer &&
            fixture->fixtureDef()->model() == model)
        {
            fixturesToModeNames.insert(fixture->id(), fixture->fixtureMode()->name());
        }
    }

    return fixturesToModeNames;
}

void FixtureEditor::applyDefinitionToFixtures(const QString &manufacturer, const QString &model,
                                              const QMap<quint32, QString> &fixturesToModeNames)
{
    QLCFixtureDef *fixtureDef = m_doc->fixtureDefCache()->fixtureDef(manufacturer, model);
    if (fixtureDef == nullptr)
        return;

    for (auto it = fixturesToModeNames.constBegin(); it != fixturesToModeNames.constEnd(); ++it)
    {
        Fixture *fixture = m_doc->fixture(it.key());
        if (fixture == nullptr)
            continue;

        QLCFixtureMode *mode = fixtureDef->mode(it.value());
        if (mode == nullptr)
        {
            QList<QLCFixtureMode*> modes = fixtureDef->modes();
            if (modes.isEmpty() == false)
                mode = modes.first();
        }

        if (mode != nullptr)
            fixture->setFixtureDefinition(fixtureDef, mode);
    }
}
