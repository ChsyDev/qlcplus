/* QLC+ live programming. SPDX-License-Identifier: Apache-2.0 */
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Rectangle {
    id: root
    anchors.fill: parent
    color: UISettings.bgMedium
    signal closeRequested()
    property var draftRows: []
    property int selectedPage: 0
    property string validation: ""
    function changeRow(index, field, value) {
        var rows = JSON.parse(JSON.stringify(draftRows))
        rows[index][field] = value
        if (field !== "reviewed") rows[index].reviewed = false
        draftRows = rows
        validation = ""
    }
    Connections {
        target: pdfImporter
        function onChanged() {
            if (!pdfImporter.busy) root.draftRows = JSON.parse(JSON.stringify(pdfImporter.rows))
        }
    }
    Component.onCompleted: if (!pdfImporter.busy) draftRows = JSON.parse(JSON.stringify(pdfImporter.rows))
    Component.onDestruction: pdfImporter.cancel()
    FileDialog {
        id: pdfDialog
        title: qsTr("Select fixture manual")
        nameFilters: [qsTr("PDF manuals (*.pdf)")]
        onAccepted: path.text = selectedFile.toString()
    }
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 12; spacing: 8
        RowLayout {
            Label { text: qsTr("Fixture from manual PDF"); color: "white"; font.pixelSize: 24; Layout.fillWidth: true }
            Button { text: qsTr("Close"); onClicked: { pdfImporter.cancel(); root.closeRequested() } }
        }
        RowLayout {
            TextField { id: path; placeholderText: qsTr("Local manual PDF"); Layout.fillWidth: true }
            Button { text: qsTr("Browse"); enabled: !pdfImporter.busy; onClicked: pdfDialog.open() }
            Label { text: qsTr("Pages"); color: "white" }
            SpinBox { id: firstPage; from: 1; to: 2000; value: 1; editable: true }
            SpinBox { id: lastPage; from: 1; to: 2000; value: 1; editable: true }
            Button { text: pdfImporter.busy ? qsTr("Cancel scan") : qsTr("Scan locally"); onClicked: pdfImporter.busy ? pdfImporter.cancel() : pdfImporter.scan(path.text, firstPage.value, lastPage.value) }
        }
        RowLayout {
            TextField { id: manufacturer; placeholderText: qsTr("Manufacturer"); Layout.fillWidth: true }
            TextField { id: fixtureModel; placeholderText: qsTr("Model and revision"); Layout.fillWidth: true }
            Label { text: qsTr("Verified travel ° (0 = unknown): pan"); color: "white" }
            SpinBox { id: pan; from: 0; to: 3600; editable: true }
            Label { text: qsTr("tilt"); color: "white" }
            SpinBox { id: tilt; from: 0; to: 3600; editable: true }
        }
        SplitView {
            Layout.fillWidth: true; Layout.fillHeight: true
            ColumnLayout {
                SplitView.preferredWidth: root.width * 0.4
                ComboBox {
                    Layout.fillWidth: true
                    model: pdfImporter.pages
                    textRole: "number"
                    onActivated: root.selectedPage = currentIndex
                }
                ScrollView {
                    Layout.fillHeight: true; Layout.fillWidth: true
                    Image {
                        width: parent.width
                        height: sourceSize.height * width / Math.max(1, sourceSize.width)
                        source: pdfImporter.pages.length > root.selectedPage ? pdfImporter.pages[root.selectedPage].image : ""
                        fillMode: Image.PreserveAspectFit
                        cache: false
                    }
                }
                Label {
                    text: pdfImporter.pages.length > root.selectedPage ? pdfImporter.pages[root.selectedPage].method : qsTr("Select the pages containing the DMX chart.")
                    color: "white"; wrapMode: Text.WordWrap; Layout.fillWidth: true
                }
            }
            ColumnLayout {
                SplitView.fillWidth: true
                Label { text: qsTr("Review modes, roles, ranges and conditions against the source."); color: "white"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                ListView {
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 8
                    model: root.draftRows
                    delegate: Frame {
                        required property var modelData
                        required property int index
                        width: ListView.view.width
                        ColumnLayout {
                            anchors.fill: parent
                            RowLayout {
                                TextField { text: modelData.mode; placeholderText: qsTr("Mode"); Layout.fillWidth: true; onEditingFinished: root.changeRow(index, "mode", text) }
                                SpinBox { from: 1; to: 512; value: modelData.channel; editable: true; onValueModified: root.changeRow(index, "channel", value) }
                                Button {
                                    text: qsTr("Page ") + modelData.page
                                    onClicked: {
                                        for (var p = 0; p < pdfImporter.pages.length; ++p)
                                            if (pdfImporter.pages[p].number === modelData.page) root.selectedPage = p
                                    }
                                }
                            }
                            RowLayout {
                                TextField { text: modelData.name; placeholderText: qsTr("Channel name"); Layout.fillWidth: true; onEditingFinished: root.changeRow(index, "name", text) }
                                ComboBox {
                                    model: ["Intensity", "Red", "Green", "Blue", "White", "Amber", "UV", "Cyan", "Magenta", "Yellow", "Pan", "Tilt", "Colour", "Gobo", "Shutter", "Speed", "Prism", "Beam", "Effect", "Maintenance", "Nothing"]
                                    currentIndex: model.indexOf(modelData.type)
                                    onActivated: root.changeRow(index, "type", currentText)
                                }
                                CheckBox { text: qsTr("Fine"); checked: modelData.fine; onToggled: root.changeRow(index, "fine", checked) }
                            }
                            RowLayout {
                                SpinBox { from: 0; to: 255; value: modelData.low; editable: true; onValueModified: root.changeRow(index, "low", value) }
                                Label { text: "–"; color: "white" }
                                SpinBox { from: 0; to: 255; value: modelData.high; editable: true; onValueModified: root.changeRow(index, "high", value) }
                                TextField { text: modelData.description; placeholderText: qsTr("Capability / conditions"); Layout.fillWidth: true; onEditingFinished: root.changeRow(index, "description", text) }
                            }
                            Label { text: modelData.source; color: "lightgray"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                            RowLayout {
                                CheckBox { text: qsTr("Reviewed against source"); checked: modelData.reviewed; onToggled: root.changeRow(index, "reviewed", checked) }
                                Button {
                                    text: qsTr("Remove")
                                    onClicked: { var rows = root.draftRows.slice(); rows.splice(index, 1); root.draftRows = rows }
                                }
                            }
                        }
                    }
                }
                RowLayout {
                    Button {
                        text: qsTr("Add missing row")
                        enabled: !pdfImporter.busy
                        onClicked: {
                            var rows = root.draftRows.slice()
                            rows.push({mode: "", channel: 1, name: "", low: 0, high: 255, type: "Effect", fine: false,
                                       description: "", page: firstPage.value, source: "Manually transcribed", reviewed: false})
                            root.draftRows = rows
                        }
                    }
                    Button {
                        text: qsTr("Create reviewed definition")
                        enabled: !pdfImporter.busy && root.draftRows.length > 0
                        onClicked: {
                            root.validation = fixtureEditor.importPdfDefinition(root.draftRows, manufacturer.text, fixtureModel.text, pan.value, tilt.value)
                            if (root.validation === "") root.closeRequested()
                        }
                    }
                }
            }
        }
        BusyIndicator { running: pdfImporter.busy; visible: running }
        Label { text: root.validation || pdfImporter.status; color: root.validation ? "orange" : "white"; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    }
}
