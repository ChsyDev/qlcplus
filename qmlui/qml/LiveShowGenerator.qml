/* QLC+ live programming. SPDX-License-Identifier: Apache-2.0 */
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    color: UISettings.bgMedium
    anchors.fill: parent
    signal closeRequested()
    property var selectedGroups: []
    function open() { liveShowGenerator.refresh() }
    function invalidate() { liveShowGenerator.cancel() }
    function recipe() {
        var families = []
        if (movement.checked) families.push("movement")
        if (colour.checked) families.push("colour")
        if (intensity.checked) families.push("intensity")
        if (gobo.checked) families.push("gobo")
        if (shutter.checked) families.push("shutter")
        return {id: recipeName.text, groups: selectedGroups, families: families,
                bpm: bpm.value, fade: fade.value, intensity: ceiling.value,
                panLow: panLow.value / 100, panHigh: panHigh.value / 100,
                tiltLow: tiltLow.value / 100, tiltHigh: tiltHigh.value / 100,
                colors: colors.text, seed: seed.value, version: 1}
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10
        RowLayout {
            Label { text: qsTr("Live show builder"); color: "white"; font.pixelSize: 26; Layout.fillWidth: true }
            Button { text: qsTr("Close"); onClicked: { liveShowGenerator.cancel(); root.closeRequested() } }
        }
        Label {
            text: qsTr("Choose your rig, review the draft, then apply. Existing patching and fixture positions are preserved.")
            color: "white"; wrapMode: Text.WordWrap; Layout.fillWidth: true
        }
        SplitView {
            Layout.fillWidth: true; Layout.fillHeight: true
            ScrollView {
                SplitView.preferredWidth: 450
                ColumnLayout {
                    width: parent.width
                    Label { text: qsTr("Recipe name"); color: "white" }
                    TextField { id: recipeName; text: "Main rig"; Layout.fillWidth: true; onTextEdited: root.invalidate() }
                    Button {
                        text: qsTr("Load saved recipe")
                        onClicked: {
                            var r = liveShowGenerator.savedRecipe(recipeName.text)
                            if (r.id === undefined) return
                            selectedGroups = r.groups
                            bpm.value = r.bpm; fade.value = r.fade; ceiling.value = r.intensity
                            panLow.value = r.panLow * 100; panHigh.value = r.panHigh * 100
                            tiltLow.value = r.tiltLow * 100; tiltHigh.value = r.tiltHigh * 100
                            colors.text = r.colors; seed.value = r.seed
                            movement.checked = r.families.indexOf("movement") >= 0
                            colour.checked = r.families.indexOf("colour") >= 0
                            intensity.checked = r.families.indexOf("intensity") >= 0
                            gobo.checked = r.families.indexOf("gobo") >= 0
                            shutter.checked = r.families.indexOf("shutter") >= 0
                            root.invalidate()
                        }
                    }
                    Label { text: qsTr("Fixture groups (uses their existing head order)"); color: "white" }
                    Repeater {
                        model: liveShowGenerator.groups
                        CheckBox {
                            text: modelData.name + " — " + modelData.heads + qsTr(" heads")
                            checked: root.selectedGroups.indexOf(modelData.id) >= 0
                            onToggled: {
                                var ids = root.selectedGroups.slice()
                                var index = ids.indexOf(modelData.id)
                                if (checked && index < 0) ids.push(modelData.id)
                                else if (!checked && index >= 0) ids.splice(index, 1)
                                root.selectedGroups = ids
                                root.invalidate()
                            }
                        }
                    }
                    Label { visible: liveShowGenerator.groups.length === 0; text: qsTr("Create a fixture group first."); color: "orange" }
                    ComboBox {
                        model: [qsTr("Custom"), qsTr("Ambient"), qsTr("Energetic"), qsTr("Theatrical")]
                        onActivated: {
                            if (currentIndex === 1) { bpm.value = 60; fade.value = 2000 }
                            if (currentIndex === 2) { bpm.value = 140; fade.value = 100 }
                            if (currentIndex === 3) { bpm.value = 90; fade.value = 1500 }
                            root.invalidate()
                        }
                    }
                    RowLayout {
                        CheckBox { id: movement; text: qsTr("Movement"); checked: true; onToggled: root.invalidate() }
                        CheckBox { id: colour; text: qsTr("Colour"); checked: true; onToggled: root.invalidate() }
                        CheckBox { id: intensity; text: qsTr("Intensity"); checked: true; onToggled: root.invalidate() }
                    }
                    RowLayout {
                        CheckBox { id: gobo; text: qsTr("Static gobos"); onToggled: root.invalidate() }
                        CheckBox { id: shutter; text: qsTr("Shutter / strobe controls"); onToggled: root.invalidate() }
                    }
                    GridLayout {
                        columns: 2
                        Label { text: qsTr("Tempo (BPM)"); color: "white" }
                        SpinBox { id: bpm; from: 20; to: 300; value: 120; editable: true; onValueModified: root.invalidate() }
                        Label { text: qsTr("Fade (milliseconds)"); color: "white" }
                        SpinBox { id: fade; from: 0; to: 10000; value: 500; stepSize: 50; editable: true; onValueModified: root.invalidate() }
                        Label { text: qsTr("Intensity ceiling (DMX)"); color: "white" }
                        SpinBox { id: ceiling; from: 0; to: 255; value: 200; editable: true; onValueModified: root.invalidate() }
                        Label { text: qsTr("Pan minimum (%)"); color: "white" }
                        SpinBox { id: panLow; from: 0; to: 100; value: 20; editable: true; onValueModified: root.invalidate() }
                        Label { text: qsTr("Pan maximum (%)"); color: "white" }
                        SpinBox { id: panHigh; from: 0; to: 100; value: 80; editable: true; onValueModified: root.invalidate() }
                        Label { text: qsTr("Tilt minimum (%)"); color: "white" }
                        SpinBox { id: tiltLow; from: 0; to: 100; value: 25; editable: true; onValueModified: root.invalidate() }
                        Label { text: qsTr("Tilt maximum (%)"); color: "white" }
                        SpinBox { id: tiltHigh; from: 0; to: 100; value: 75; editable: true; onValueModified: root.invalidate() }
                        Label { text: qsTr("Pattern phase seed"); color: "white" }
                        SpinBox { id: seed; from: 0; to: 359; value: 0; editable: true; onValueModified: root.invalidate() }
                    }
                    Label { text: qsTr("Palette (comma-separated hex colours)"); color: "white" }
                    TextField { id: colors; text: "#9c27ff,#ff308c,#19d9ff"; Layout.fillWidth: true; onTextEdited: root.invalidate() }
                    CheckBox { id: consolePage; text: qsTr("Create a Virtual Console page if absent"); checked: true }
                    Button { text: qsTr("Preview changes"); onClicked: liveShowGenerator.preview(root.recipe()) }
                }
            }
            ColumnLayout {
                SplitView.fillWidth: true
                Label { text: qsTr("Change preview"); color: "white"; font.pixelSize: 20 }
                ListView {
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                    model: liveShowGenerator.draft
                    delegate: RowLayout {
                        required property var modelData
                        width: ListView.view.width
                        Label { text: modelData.name + "\n" + modelData.action; color: "white"; wrapMode: Text.Wrap; Layout.fillWidth: true }
                        CheckBox {
                            visible: modelData.id !== undefined
                            text: qsTr("Lock")
                            checked: !!modelData.locked
                            onToggled: liveShowGenerator.setLocked(modelData.id, checked)
                        }
                    }
                }
                Label { text: liveShowGenerator.status; color: "white"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                Button { text: qsTr("Apply reviewed draft"); enabled: liveShowGenerator.draft.length > 0; onClicked: liveShowGenerator.apply(consolePage.checked) }
                Label { text: qsTr("Preview sends no DMX. Apply creates editable QLC+ functions and controls; use Operate mode to run them."); color: "lightgray"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            }
        }
    }
}
