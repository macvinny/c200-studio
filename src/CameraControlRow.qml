import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Templates as T

ColumnLayout {
    id: row
    required property string controlKey
    required property string controlLabel
    required property var control
    required property bool busy
    required property color accentColor
    required property color panelColor
    required property color fieldFocusColor
    required property color outlineColor
    required property color unitColor
    required property int cornerRadius
    required property real sideInset

    signal editRequested(string key, int value)

    // UVC offsets are in arcseconds. Use whole degrees when the driver range permits.
    readonly property bool angularOffset: controlKey === "pan_absolute" || controlKey === "tilt_absolute"
    readonly property int unitsPerValue: angularOffset
        && [control.minimum, control.maximum, control.step, control.value].every(value => value % 3600 === 0) ? 3600 : 1
    readonly property int minimumValue: (control.minimum ?? 0) / unitsPerValue
    readonly property int maximumValue: (control.maximum ?? 1) / unitsPerValue
    readonly property int valueStep: (control.step || 1) / unitsPerValue
    readonly property int confirmedValue: (control.value ?? 0) / unitsPerValue
    readonly property string unit: angularOffset ? (unitsPerValue === 3600 ? "°" : "″")
        : controlKey === "white_balance_temperature" ? "K" : ""
    readonly property string label: unit ? controlLabel + " (" + unit + ")" : controlLabel

    function requestValue(value: real) {
        const requested = Math.round(value) * unitsPerValue
        if (requested !== control.value)
            editRequested(controlKey, requested)
    }

    function optionLabel(label: string): string {
        if (label === "Disabled") return qsTr("Off")
        if (label === "Manual Mode") return qsTr("Manual")
        if (label === "Auto Mode") return qsTr("Automatic")
        return label
    }

    component EditorBackground: Rectangle {
        required property T.Control editor
        color: editor.activeFocus || editor.hovered ? row.fieldFocusColor : row.panelColor
        border.color: editor.activeFocus ? row.accentColor : row.outlineColor
        radius: row.cornerRadius
    }
    Layout.fillWidth: true
    Layout.leftMargin: sideInset
    Layout.rightMargin: sideInset
    spacing: 0

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 6
        Layout.minimumHeight: 30

        Label {
            Layout.fillWidth: true
            text: row.controlLabel
            wrapMode: Text.WordWrap
        }

        SpinBox {
            id: exactValue
            objectName: "controlValue-" + row.controlKey
            Layout.preferredWidth: 104
            Layout.preferredHeight: 30
            readonly property TextInput numberInput: contentItem as TextInput
            readonly property int unitGap: row.unit === "K" ? 3 : 0
            leftPadding: 8
            rightPadding: row.unit ? leftPadding + unitLabel.implicitWidth + unitGap : leftPadding
            topPadding: 2
            bottomPadding: 2
            background: EditorBackground {
                editor: exactValue

                Label {
                    id: unitLabel
                    objectName: "controlUnit-" + row.controlKey
                    // Keep the unit next to the editable digits and raise the degree mark to match the field of view.
                    x: exactValue.numberInput ? exactValue.numberInput.x - parent.x + exactValue.unitGap
                        + Math.min(exactValue.numberInput.width,
                                   (exactValue.numberInput.width + exactValue.numberInput.contentWidth) / 2) : 0
                    y: exactValue.numberInput ? exactValue.numberInput.y - parent.y
                        + exactValue.numberInput.baselineOffset - baselineOffset - (row.unit === "°" ? 3 : 0) : 0
                    visible: row.unit.length > 0
                    text: row.unit
                    color: row.unitColor
                    font: exactValue.font
                    Accessible.ignored: true
                }
            }
            up.indicator: Item { width: 0; height: 0 }
            down.indicator: Item { width: 0; height: 0 }
            visible: row.control.kind === "slider"
            enabled: Boolean(row.control.enabled) && !row.busy
            editable: true
            from: row.minimumValue
            to: row.maximumValue
            stepSize: row.valueStep
            textFromValue: (value, locale) => Number(value).toLocaleString(locale, "f", 0)
                .split(locale.groupSeparator).join("")
            valueFromText: (text, locale) => Number.fromLocaleString(locale, text)
            readonly property int cameraValue: adjuster.pressed
                ? Math.round(adjuster.value) : row.confirmedValue
            value: cameraValue
            onEnabledChanged: if (enabled) value = Qt.binding(() => cameraValue)
            Accessible.name: row.label
            ToolTip.visible: invalidStep.running
            ToolTip.text: qsTr("Use a step of %1.").arg(stepSize)
            Timer { id: invalidStep; interval: 2500 }
            onValueModified: {
                if ((value - from) % stepSize !== 0) {
                    value = Qt.binding(() => cameraValue)
                    invalidStep.restart()
                } else {
                    row.requestValue(value)
                }
            }
        }

        Switch {
            id: toggle
            objectName: "controlToggle-" + row.controlKey
            padding: 0
            visible: row.control.kind === "toggle"
            enabled: Boolean(row.control.enabled) && !row.busy
            checked: Boolean(row.control.value)
            onEnabledChanged: if (enabled) checked = Qt.binding(() => Boolean(row.control.value))
            Accessible.name: row.controlLabel
            onToggled: row.editRequested(row.controlKey, checked ? 1 : 0)
        }

        ComboBox {
            id: choice
            objectName: "controlChoice-" + row.controlKey
            Layout.preferredWidth: 104
            Layout.preferredHeight: 30
            padding: 5
            leftPadding: 16
            rightPadding: 16
            topPadding: 2
            bottomPadding: 2
            background: EditorBackground { editor: choice }
            indicator: Label {
                x: choice.mirrored ? choice.padding : choice.width - width - choice.padding
                y: (choice.height - height) / 2
                width: 10
                text: "▾"
                horizontalAlignment: Text.AlignHCenter
            }
            contentItem: Label {
                text: choice.displayText
                font: choice.font
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            visible: row.control.kind === "menu"
            enabled: Boolean(row.control.enabled) && !row.busy
            textRole: "label"
            valueRole: "value"
            model: (row.control.options || []).map(option => ({
                value: option.value, label: row.optionLabel(option.label)
            }))
            delegate: T.ItemDelegate {
                id: choiceOption
                required property var model
                required property int index
                objectName: "controlOption-" + row.controlKey + "-" + index
                width: ListView.view.width
                height: choice.height
                text: model.label
                font: choice.font
                highlighted: choice.highlightedIndex === index
                hoverEnabled: true

                background: Rectangle {
                    color: choiceOption.highlighted
                        ? Qt.alpha(row.accentColor, 0.14) : "transparent"
                }

                contentItem: Label {
                    text: choiceOption.text
                    color: choice.currentIndex === choiceOption.index ? row.accentColor : choice.contentItem.color
                    font: choice.contentItem.font
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
            }
            popup: Popup {
                y: choice.height + 3
                width: choice.width
                padding: 1
                topMargin: 6
                bottomMargin: 6
                height: choice.count * choice.height + topPadding + bottomPadding

                background: Rectangle {
                    color: row.panelColor
                    border.color: row.outlineColor
                    radius: row.cornerRadius
                }

                contentItem: ListView {
                    clip: true
                    model: choice.delegateModel
                    currentIndex: choice.highlightedIndex
                    highlightMoveDuration: 0
                    ScrollIndicator.vertical: ScrollIndicator { }
                }
            }
            currentValue: row.control.value
            Accessible.name: row.controlLabel
            Material.roundedScale: row.cornerRadius
            onActivated: function(index) {
                const option = row.control.options[index]
                if (option) row.editRequested(row.controlKey, option.value)
            }
        }
    }

    Slider {
        id: adjuster
        objectName: "controlSlider-" + row.controlKey
        Layout.fillWidth: true
        Layout.preferredHeight: 20
        padding: 0
        background: Rectangle {
            y: (adjuster.height - height) / 2
            width: adjuster.width
            height: 4
            radius: height / 2
            color: Qt.alpha(row.accentColor, 0.33)
            readonly property real thumbCenter: adjuster.handle.x + adjuster.handle.width / 2 - x
            opacity: adjuster.enabled ? 1 : 0.5

            Rectangle {
                width: adjuster.mirrored ? parent.width - parent.thumbCenter : parent.thumbCenter
                height: parent.height
                x: adjuster.mirrored ? parent.width - width : 0
                radius: parent.radius
                color: row.accentColor
            }
        }
        visible: row.control.kind === "slider"
        enabled: Boolean(row.control.enabled) && !row.busy
        from: row.minimumValue
        to: row.maximumValue
        stepSize: row.valueStep
        value: row.confirmedValue
        onEnabledChanged: if (enabled) value = Qt.binding(() => row.confirmedValue)
        Accessible.name: row.label
        onPressedChanged: if (!pressed) row.requestValue(value)
        onMoved: if (!pressed) row.requestValue(value)
    }

    Rectangle {
        objectName: "controlDivider-" + row.controlKey
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        Layout.topMargin: 6
        color: row.outlineColor
        opacity: 0.45
    }
}
