import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Templates as T
import QtQuick.Layouts
import QtMultimedia

ApplicationWindow {
    id: win
    width: 1080
    height: 720
    minimumWidth: 760
    minimumHeight: 540
    visible: true
    title: "C200 Studio"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property color panel: theme.colors.lighter_background || theme.background
    readonly property color borderColor: theme.colors.selection || theme.foreground
    readonly property color muted: Qt.tint(theme.foreground, Qt.rgba(theme.background.r, theme.background.g, theme.background.b, 0.26))
    readonly property var lensKeys: ["auto_exposure", "exposure_time_absolute",
                                     "focus_absolute", "focus_automatic_continuous"]
    readonly property var framingKeys: ["fov", "zoom_absolute", "pan_absolute",
                                        "tilt_absolute", "horizontal_flip", "vertical_screen"]
    readonly property bool popupOpen: help.opened
    readonly property bool editingValue: activeFocusItem instanceof TextInput

    component ControlBackground: Rectangle {
        required property T.Control control
        color: control.enabled && (control.hovered || control.activeFocus) ? theme.background : win.panel
        border.color: control.activeFocus ? theme.accent : win.borderColor
        radius: theme.radius
    }

    component ActionButton: Button {
        id: action
        width: actions.buttonWidth
        height: actions.buttonHeight
        padding: 6
        focusPolicy: Qt.TabFocus
        topInset: 0
        bottomInset: 0
        font.pixelSize: 13
        background: ControlBackground {
            control: action
            color: action.down ? win.borderColor : action.hovered ? theme.background : win.panel
        }
        contentItem: Label {
            text: action.text
            font: action.font
            color: action.enabled ? theme.foreground : win.muted
            opacity: action.enabled ? 1 : 0.5
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
        }
    }

    function statusMessage(): string {
        const notes = backend.status ? [backend.status] : []
        const separator = win.rightToLeft ? "، " : ", "
        if (backend.unverifiedDefaults.length)
            notes.push(qsTr("Left %1 unchanged. No confirmed factory defaults.").arg(backend.unverifiedDefaults.map(win.labelFor).join(separator)))
        if (backend.failedDefaults.length)
            notes.push(qsTr("Could not restore %1.").arg(backend.failedDefaults.map(win.labelFor).join(separator)))
        return notes.join(" ")
    }

    function group(key) {
        if (win.framingKeys.includes(key)) return 2
        if (win.lensKeys.includes(key)) return 1
        return 0
    }

    function labelFor(key) {
        switch (key) {
        case "fov": return qsTr("Field of view")
        case "horizontal_flip": return qsTr("Horizontal flip")
        case "vertical_screen": return qsTr("Portrait mode")
        case "brightness": return qsTr("Brightness")
        case "contrast": return qsTr("Contrast ratio")
        case "saturation": return qsTr("Saturation")
        case "white_balance_automatic": return qsTr("Auto white balance")
        case "gamma": return qsTr("Gamma")
        case "power_line_frequency": return qsTr("Anti-flicker")
        case "white_balance_temperature": return qsTr("Color temperature")
        case "sharpness": return qsTr("Sharpness")
        case "exposure_time_absolute": return qsTr("Exposure time")
        case "auto_exposure": return qsTr("Exposure mode")
        case "pan_absolute": return qsTr("Horizontal offset")
        case "tilt_absolute": return qsTr("Vertical offset")
        case "focus_absolute": return qsTr("Focus")
        case "focus_automatic_continuous": return qsTr("Autofocus")
        case "zoom_absolute": return qsTr("Zoom")
        default: return key
        }
    }

    Shortcut { sequence: "R"; enabled: !win.popupOpen && !win.editingValue && backend.previewFailed && !backend.busy; onActivated: backend.retryPreview() }
    Shortcut {
        sequence: "Ctrl+Shift+R"
        enabled: !win.popupOpen && backend.available && !backend.busy
        onActivated: backend.restoreDefaults()
    }
    Shortcut { sequence: "1"; enabled: !win.popupOpen && !win.editingValue; onActivated: tabs.currentIndex = 0 }
    Shortcut { sequence: "2"; enabled: !win.popupOpen && !win.editingValue; onActivated: tabs.currentIndex = 1 }
    Shortcut { sequence: "3"; enabled: !win.popupOpen && !win.editingValue; onActivated: tabs.currentIndex = 2 }
    Shortcut { sequence: "Ctrl+Z"; enabled: backend.canUndo && !win.popupOpen && !win.editingValue; onActivated: backend.undo() }
    Shortcut { sequence: "Ctrl+Shift+Z"; enabled: backend.canRedo && !win.popupOpen && !win.editingValue; onActivated: backend.redo() }
    Shortcut { sequence: "?"; enabled: !win.popupOpen && !win.editingValue; onActivated: help.open() }
    Shortcut { sequence: "Q"; enabled: !win.popupOpen && !win.editingValue; onActivated: win.close() }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 22
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Label {
                    Layout.fillWidth: true
                    text: "Anker PowerConf C200"
                    font.pixelSize: 25
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }

                ToolButton {
                    objectName: "shortcutsButton"
                    text: "?"
                    Accessible.name: qsTr("Keyboard shortcuts")
                    Material.roundedScale: theme.radius
                    onClicked: help.open()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 16

                Rectangle {
                    objectName: "previewFrame"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 290
                    color: win.panel
                    border.color: win.borderColor
                    radius: theme.radius
                    clip: true

                    Loader {
                        id: view
                        anchors.fill: parent
                        anchors.margins: 1
                        active: backend.available
                        visible: backend.preview
                        sourceComponent: VideoOutput {
                            objectName: "livePreview"
                            fillMode: VideoOutput.PreserveAspectFit
                            // The hardware mirror setting is visible in the unmodified preview.
                            mirrored: false
                            Component.onCompleted: backend.attachPreview(videoSink)
                            Component.onDestruction: backend.attachPreview(null)
                        }
                    }

                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 48, 310)
                        spacing: 11
                        visible: !backend.preview

                        Label {
                            Layout.fillWidth: true
                            text: backend.previewMessage || backend.status
                            horizontalAlignment: Text.AlignHCenter
                            color: win.muted
                            wrapMode: Text.WordWrap
                        }
                        Button {
                            Layout.alignment: Qt.AlignHCenter
                            visible: backend.previewFailed
                            enabled: !backend.busy
                            text: qsTr("Retry preview")
                            Material.roundedScale: theme.radius
                            onClicked: backend.retryPreview()
                        }
                    }

                }

                ColumnLayout {
                    Layout.fillWidth: false
                    Layout.preferredWidth: 360
                    Layout.minimumWidth: 320
                    Layout.maximumWidth: 360
                    Layout.fillHeight: true
                    spacing: 8

                    TabBar {
                        id: tabs
                        objectName: "controlTabs"
                        Layout.fillWidth: true
                        onCurrentIndexChanged: {
                            settingsFlick.cancelFlick()
                            settingsFlick.contentY = 0
                        }
                        TabButton { text: qsTr("Image"); leftPadding: 4; rightPadding: 4; Material.roundedScale: theme.radius }
                        TabButton { text: qsTr("Lens"); leftPadding: 4; rightPadding: 4; Material.roundedScale: theme.radius }
                        TabButton { text: qsTr("Framing"); leftPadding: 4; rightPadding: 4; Material.roundedScale: theme.radius }
                    }

                    ScrollView {
                        id: settings
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        clip: true
                        contentWidth: availableWidth
                        readonly property real rowInset: Math.max(10, ScrollBar.vertical.implicitWidth + 2)
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                        Flickable {
                            id: settingsFlick
                            contentWidth: width
                            contentHeight: rows.height

                            ColumnLayout {
                                id: rows
                                width: settingsFlick.width
                                spacing: 0

                                Repeater {
                                    model: backend.controlKeys

                                    // Keep the controls alive when only the selected tab changes.
                                    delegate: CameraControlRow {
                                        required property string modelData
                                        controlKey: modelData
                                        controlLabel: win.labelFor(modelData)
                                        control: backend.controls.find(entry => entry.key === modelData) || ({})
                                        visible: Boolean(control.enabled) && win.group(modelData) === tabs.currentIndex
                                                 && (modelData !== "horizontal_flip" || backend.captureActive)
                                        busy: (backend.busy && !backend.editing) || backend.pendingControls.includes(modelData)
                                        accentColor: theme.accent
                                        panelColor: win.panel
                                        fieldFocusColor: theme.background
                                        outlineColor: win.borderColor
                                        unitColor: Qt.alpha(win.muted, 0.5)
                                        cornerRadius: theme.radius
                                        sideInset: settings.rowInset
                                        onEditRequested: (key, value) => backend.setControl(key, value)
                                    }
                                }
                            }
                        }
                    }

                    Row {
                        id: actions
                        Layout.fillWidth: true
                        readonly property int buttonWidth: Math.floor((width - 16) / 3)
                        readonly property int buttonHeight: Math.ceil(Math.max(38,
                            restore.contentItem.implicitHeight + 2 * restore.padding,
                            undo.contentItem.implicitHeight + 2 * undo.padding,
                            redo.contentItem.implicitHeight + 2 * redo.padding))
                        spacing: (width - 3 * buttonWidth) / 2

                        ActionButton {
                            id: restore
                            objectName: "restoreButton"
                            text: qsTr("Restore defaults")
                            enabled: backend.available && !backend.busy
                            onClicked: backend.restoreDefaults()
                        }
                        ActionButton {
                            id: undo
                            objectName: "undoButton"
                            text: qsTr("Undo")
                            enabled: backend.canUndo
                            onClicked: backend.undo()
                        }
                        ActionButton {
                            id: redo
                            objectName: "redoButton"
                            text: qsTr("Redo")
                            enabled: backend.canRedo
                            onClicked: backend.redo()
                        }
                    }

                }
            }

            Label {
                Layout.fillWidth: true
                objectName: "cameraStatus"
                visible: backend.available && text.length > 0
                text: win.statusMessage()
                color: win.muted
                wrapMode: Text.WordWrap
            }
        }
    }

    Dialog {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: Math.min(420, win.width - 36)
        title: qsTr("Keyboard shortcuts")
        Material.roundedScale: theme.radius
        closePolicy: Popup.CloseOnEscape
        padding: 20
        spacing: 14
        header: RowLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: help.padding
                Layout.topMargin: help.padding
                text: help.title
                font.pixelSize: 17
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.rightMargin: help.padding
                Layout.topMargin: help.padding
                text: qsTr("Press Esc to close")
                color: win.muted
            }
        }
        Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        background: Rectangle {
            color: theme.background
            radius: theme.radius
            border.color: win.borderColor
        }
        contentItem: GridLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            columns: 2
            columnSpacing: 22
            rowSpacing: 10
            Label { text: "R"; font.family: "monospace" }
            Label { text: qsTr("Retry preview") }
            Label { text: "Ctrl+Shift+R"; font.family: "monospace" }
            Label { text: qsTr("Restore defaults") }
            Label { text: "1 / 2 / 3"; font.family: "monospace" }
            Label { text: qsTr("Switch tabs") }
            Label { text: "Ctrl+Z"; font.family: "monospace" }
            Label { text: qsTr("Undo") }
            Label { text: "Ctrl+Shift+Z"; font.family: "monospace" }
            Label { text: qsTr("Redo") }
            Label { text: "Q"; font.family: "monospace" }
            Label { text: qsTr("Quit") }
        }
    }

}
