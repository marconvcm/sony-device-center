import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes

// Quick controls opened from the notification-area icon (TrayIcon.cpp).
// Positioned and shown from C++; hides itself when it loses focus.
// Colors mirror the design tokens in Main.qml: keep the two in step.
Window {
    id: flyout
    width: 360
    height: panel.implicitHeight
    visible: false
    color: "transparent"
    title: "Sony Device Center"
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint

    readonly property color bg:          "#0A0B0F"
    readonly property color surface:     "#14161E"
    readonly property color surfaceHi:   "#1B1E29"
    readonly property color surfaceSunk: "#0E1016"
    readonly property color line:        "#22252F"
    readonly property color lineHi:      "#2F3341"
    readonly property color accent:      "#7C5CFF"
    readonly property color accentSoft:  "#A78BFA"
    readonly property color success:     "#2DD4A7"
    readonly property color danger:      "#FF5A5F"
    readonly property color txt:         "#F4F6FA"
    readonly property color txtDim:      "#98A1B2"
    readonly property color txtFaint:    "#5C6473"

    readonly property var icons: ({
        anc:      "M12 3l7.5 3v6.2c0 4.6-3.2 7.6-7.5 9-4.3-1.4-7.5-4.4-7.5-9V6z",
        ambient:  "M7 9.5a5 5 0 0 1 10 0c0 3-2.6 3.8-3 6.2-.3 1.9-1.4 3.3-3.2 3.3-1.4 0-2.4-.8-2.8-2 M10 9.8a2 2 0 0 1 4 0c0 1.2-1 1.6-1.4 2.4 M19.4 7.2a8 8 0 0 1 0 6.6",
        off:      "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18z M5.6 5.6l12.8 12.8",
        voice:    "M9 11a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M3.5 19.5a5.5 5.5 0 0 1 11 0 M17 6.5a4 4 0 0 1 0 5 M19.6 4.3a7.3 7.3 0 0 1 0 9.4",
        sliders:  "M6 21v-6.4 M6 11.2V3 M12 21v-9.6 M12 8V3 M18 21v-4 M18 13.6V3 M3.6 13h4.8 M9.6 10h4.8 M15.6 15h4.8",
        sparkle:  "M11 3l1.7 4.9L17.6 9.6 12.7 11.3 11 16.2 9.3 11.3 4.4 9.6 9.3 7.9z M18 15.4l.75 2.1 2.1.75-2.1.75-.75 2.1-.75-2.1-2.1-.75 2.1-.75z",
        chat:     "M4 5h11a1.5 1.5 0 0 1 1.5 1.5v6A1.5 1.5 0 0 1 15 14H9l-3.5 3v-3H4a1.5 1.5 0 0 1-1.5-1.5v-6A1.5 1.5 0 0 1 4 5z M19 9h.5A1.5 1.5 0 0 1 21 10.5v6a1.5 1.5 0 0 1-1.5 1.5H19v3l-3.5-3H11",
        focus:    "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18z M12 7.5a4.5 4.5 0 1 0 0 9 4.5 4.5 0 0 0 0-9z M12 11.2a.8.8 0 1 0 0 1.6.8.8 0 0 0 0-1.6z",
        walk:     "M13 4.5a1.5 1.5 0 1 0 0-3 1.5 1.5 0 0 0 0 3z M9.5 21l2-6.5 2.5 2.5v4 M8 12l1.5-4.5 3.5-.5 2.5 3.5 2.5 1 M11.5 14.5L13 7",
        people:   "M8 10a2.5 2.5 0 1 0 0-5 2.5 2.5 0 0 0 0 5z M16 10a2.5 2.5 0 1 0 0-5 2.5 2.5 0 0 0 0 5z M3 19a5 5 0 0 1 10 0 M11 19a5 5 0 0 1 10 0",
        settings: "M12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 0 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 0 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 0 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9a1.65 1.65 0 0 0 1.51 1H21a2 2 0 0 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z",
        power:    "M12 3.5v8 M6.6 6.6a7.6 7.6 0 1 0 10.8 0",
        close:    "M6 6l12 12 M18 6L6 18",
        chevrons: "M8 9.5l4-4 4 4 M8 14.5l4 4 4-4"
    })

    readonly property bool live: controller.connected
    readonly property string mode: controller.noiseControlMode

    // Same lists as the Sound page in Main.qml.
    readonly property var eqPresets: controller.tenBandEqualizer ? [
        { id: 0x00, name: "Off" },   { id: 0x30, name: "Heavy" }, { id: 0x31, name: "Clear" },
        { id: 0x32, name: "Hard" },  { id: 0x33, name: "Soft" },  { id: 0x20, name: "Game" },
        { id: 0xa0, name: "Manual" }, { id: 0xa1, name: "Custom 1" }, { id: 0xa2, name: "Custom 2" }
    ] : [
        { id: 0x00, name: "Off" }, { id: 0x16, name: "Bass Boost" }, { id: 0x15, name: "Treble Boost" },
        { id: 0x14, name: "Vocal" }, { id: 0x10, name: "Bright" }, { id: 0x11, name: "Excited" },
        { id: 0x12, name: "Mellow" }, { id: 0x13, name: "Relaxed" }, { id: 0x17, name: "Speech" },
        { id: 0xa0, name: "Custom" }
    ]

    onActiveChanged: if (!active && visible) hide()
    onVisibleChanged: if (visible) intro.restart()

    Shortcut { sequence: "Esc"; onActivated: flyout.hide() }

    // ------------------------------------------------------------
    // Pieces
    // ------------------------------------------------------------

    component Glyph: Item {
        id: glyph
        property string path: ""
        property real size: 18
        property color color: flyout.txtDim
        property real weight: 1.8
        implicitWidth: size
        implicitHeight: size
        Shape {
            anchors.fill: parent
            antialiasing: true
            ShapePath {
                strokeColor: glyph.color
                strokeWidth: glyph.weight
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                scale: Qt.size(glyph.size / 24, glyph.size / 24)
                PathSvg { path: glyph.path }
            }
        }
    }

    component Divider: Rectangle {
        Layout.fillWidth: true
        Layout.topMargin: 6
        Layout.bottomMargin: 6
        implicitHeight: 1
        color: flyout.line
    }

    // Switch that snaps back to the device's reported value after each update,
    // like NeoSwitch in Main.qml, so a rejected command does not leave it lying.
    component FlyoutSwitch: Switch {
        id: sw
        property bool confirmedChecked: false
        checked: confirmedChecked
        Connections {
            target: controller
            function onStateChanged() { sw.checked = Qt.binding(function() { return sw.confirmedChecked }) }
        }
        implicitWidth: 44
        implicitHeight: 24
        hoverEnabled: true
        indicator: Rectangle {
            implicitWidth: 44
            implicitHeight: 24
            radius: height / 2
            color: sw.checked ? flyout.accent : flyout.surfaceSunk
            border.width: 1
            border.color: sw.checked ? flyout.accent : (sw.hovered ? flyout.lineHi : flyout.line)
            Behavior on color { ColorAnimation { duration: 160 } }
            Rectangle {
                width: 18; height: 18; radius: 9
                y: 3
                x: sw.checked ? parent.width - width - 3 : 3
                color: sw.checked ? "white" : flyout.txtDim
                Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutBack; easing.overshoot: 1.3 } }
            }
        }
        contentItem: Item {}
    }

    // Icon, label, and a control on the right.
    component SettingRow: RowLayout {
        id: row
        property string glyphPath: ""
        property string label: ""
        default property alias control: slot.data
        Layout.fillWidth: true
        Layout.preferredHeight: 40
        spacing: 12
        Glyph { path: row.glyphPath; size: 18; color: flyout.txtDim }
        Text {
            Layout.fillWidth: true
            text: row.label
            color: flyout.txt
            font.pixelSize: 14
            elide: Text.ElideRight
        }
        Item {
            id: slot
            implicitWidth: childrenRect.width
            implicitHeight: childrenRect.height
        }
    }

    component ModeButton: Item {
        id: mb
        property string glyphPath: ""
        property string label: ""
        property bool current: false
        signal clicked()
        implicitWidth: 76
        implicitHeight: 92

        Rectangle {
            id: disc
            width: 52; height: 52; radius: 26
            anchors.horizontalCenter: parent.horizontalCenter
            color: mb.current ? flyout.accentSoft : (mbHover.hovered ? flyout.lineHi : flyout.surfaceHi)
            border.width: 1
            border.color: mb.current ? flyout.accentSoft : flyout.line
            scale: mbTap.pressed ? 0.94 : 1.0
            Behavior on color { ColorAnimation { duration: 160 } }
            Behavior on scale { NumberAnimation { duration: 140 } }
            Glyph {
                anchors.centerIn: parent
                path: mb.glyphPath
                size: 22
                color: mb.current ? flyout.bg : flyout.txt
            }
        }
        Text {
            anchors.top: disc.bottom
            anchors.topMargin: 8
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: mb.label
            color: mb.current ? flyout.txt : flyout.txtDim
            font.pixelSize: 12
            font.bold: mb.current
        }
        HoverHandler { id: mbHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { id: mbTap; onTapped: mb.clicked() }
    }

    component SceneChip: Rectangle {
        id: chip
        property string glyphPath: ""
        property string label: ""
        property bool current: false
        signal clicked()
        implicitWidth: chipRow.implicitWidth + 24
        implicitHeight: 34
        radius: height / 2
        color: chip.current ? Qt.rgba(flyout.accent.r, flyout.accent.g, flyout.accent.b, 0.22)
             : chipHover.hovered ? flyout.lineHi : flyout.surfaceHi
        border.width: 1
        border.color: chip.current ? flyout.accent : flyout.line
        Behavior on color { ColorAnimation { duration: 160 } }
        RowLayout {
            id: chipRow
            anchors.centerIn: parent
            spacing: 6
            Glyph { path: chip.glyphPath; size: 15; color: flyout.accentSoft }
            Text { text: chip.label; color: flyout.txt; font.pixelSize: 13; font.bold: true }
        }
        HoverHandler { id: chipHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: chip.clicked() }
    }

    component FooterLink: Item {
        id: link
        property string glyphPath: ""
        property string label: ""
        signal clicked()
        implicitWidth: linkRow.implicitWidth
        implicitHeight: 32
        RowLayout {
            id: linkRow
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            Glyph { path: link.glyphPath; size: 16; color: linkHover.hovered ? flyout.txt : flyout.txtDim }
            Text { text: link.label; color: linkHover.hovered ? flyout.txt : flyout.txtDim; font.pixelSize: 13 }
        }
        HoverHandler { id: linkHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: link.clicked() }
    }

    // ------------------------------------------------------------
    // Panel
    // ------------------------------------------------------------

    Rectangle {
        id: panel
        width: flyout.width
        implicitHeight: content.implicitHeight + 40
        radius: 14
        color: flyout.surface
        border.width: 1
        border.color: flyout.lineHi
        opacity: 0
        transform: Translate { id: lift; y: 0 }

        ParallelAnimation {
            id: intro
            NumberAnimation { target: panel; property: "opacity"; from: 0; to: 1; duration: 160; easing.type: Easing.OutCubic }
            NumberAnimation { target: lift; property: "y"; from: 10; to: 0; duration: 220; easing.type: Easing.OutCubic }
        }

        ColumnLayout {
            id: content
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 20
            spacing: 4

            // Header: artwork, name, battery, close.
            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                Image {
                    Layout.preferredWidth: 60
                    Layout.preferredHeight: 60
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    mipmap: true
                    source: controller.heroImagePath.length ? "../" + controller.heroImagePath : ""
                    opacity: flyout.live ? 1.0 : 0.4
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text {
                        Layout.fillWidth: true
                        text: controller.deviceName.length ? controller.deviceName : "Sony Device Center"
                        color: flyout.txt
                        font.pixelSize: 18
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    RowLayout {
                        spacing: 8
                        visible: flyout.live && controller.batteryLevel >= 0
                        // Battery outline with a proportional fill.
                        Item {
                            implicitWidth: 28
                            implicitHeight: 14
                            Rectangle {
                                id: cell
                                width: 25; height: 14; radius: 4
                                color: "transparent"
                                border.width: 1.5
                                border.color: flyout.txtDim
                                Rectangle {
                                    x: 3; y: 3
                                    height: parent.height - 6
                                    width: Math.max(2, (parent.width - 6) * Math.max(0, controller.batteryLevel) / 100)
                                    radius: 1.5
                                    color: controller.batteryLevel <= 20 ? flyout.danger : flyout.txt
                                }
                            }
                            Rectangle { x: 26; y: 4.5; width: 2; height: 5; radius: 1; color: flyout.txtDim }
                        }
                        Text {
                            text: controller.batteryLevel + "%" + (controller.isCharging ? "  Charging" : "")
                            color: flyout.txt
                            font.pixelSize: 15
                            font.bold: true
                        }
                    }
                    Text {
                        visible: !flyout.live
                        text: controller.searching ? "Looking for your headphones" : "Not connected"
                        color: flyout.txtDim
                        font.pixelSize: 13
                    }
                }

                Item {
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: 30
                    implicitHeight: 30
                    Rectangle {
                        anchors.fill: parent
                        radius: 8
                        color: closeHover.hovered ? flyout.surfaceHi : "transparent"
                    }
                    Glyph { anchors.centerIn: parent; path: flyout.icons.close; size: 16; color: flyout.txtDim }
                    HoverHandler { id: closeHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: flyout.hide() }
                }
            }

            // Everything below the header needs a connected headset.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: 14
                spacing: 4
                visible: flyout.live

                // Noise control modes the headset supports.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 6
                    spacing: 0
                    Item { Layout.fillWidth: true }
                    ModeButton {
                        visible: controller.hasAnc
                        glyphPath: flyout.icons.anc
                        label: "Noise Canceling"
                        current: flyout.mode === "cancelling"
                        onClicked: controller.setAnc(true)
                    }
                    Item { Layout.fillWidth: true; visible: controller.hasAnc }
                    ModeButton {
                        visible: controller.hasAmbient
                        glyphPath: flyout.icons.ambient
                        label: "Ambient Sound"
                        current: flyout.mode === "ambient"
                        onClicked: controller.setAmbient(controller.ambientLevel, controller.focusOnVoice)
                    }
                    Item { Layout.fillWidth: true; visible: controller.hasAmbient }
                    ModeButton {
                        glyphPath: flyout.icons.off
                        label: "Off"
                        current: flyout.mode === "off"
                        onClicked: controller.setNoiseControlOff()
                    }
                    Item { Layout.fillWidth: true }
                }

                // Ambient level, only while Ambient Sound is on.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    spacing: 12
                    visible: controller.hasAmbient && flyout.mode === "ambient"

                    Glyph { path: flyout.icons.ambient; size: 18; color: flyout.txtDim }
                    Slider {
                        id: ambientSlider
                        property real confirmedValue: Math.max(1, controller.ambientLevel)
                        Layout.fillWidth: true
                        from: 1; to: 20; stepSize: 1
                        value: confirmedValue
                        Connections {
                            target: controller
                            function onStateChanged() { ambientSlider.value = Qt.binding(function() { return ambientSlider.confirmedValue }) }
                        }
                        onMoved: controller.setAmbient(Math.round(value), controller.focusOnVoice)
                        background: Rectangle {
                            x: ambientSlider.leftPadding
                            y: ambientSlider.topPadding + ambientSlider.availableHeight / 2 - height / 2
                            width: ambientSlider.availableWidth
                            height: 6
                            radius: 3
                            color: flyout.lineHi
                            Rectangle {
                                width: ambientSlider.visualPosition * parent.width
                                height: parent.height
                                radius: 3
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0.0; color: flyout.accent }
                                    GradientStop { position: 1.0; color: flyout.accentSoft }
                                }
                            }
                        }
                        handle: Rectangle {
                            x: ambientSlider.leftPadding + ambientSlider.visualPosition * (ambientSlider.availableWidth - width)
                            y: ambientSlider.topPadding + ambientSlider.availableHeight / 2 - height / 2
                            width: 22; height: 22; radius: 11
                            color: "white"
                            scale: ambientSlider.pressed ? 1.12 : 1.0
                            Behavior on scale { NumberAnimation { duration: 120 } }
                        }
                    }
                    Text {
                        Layout.preferredWidth: 22
                        horizontalAlignment: Text.AlignRight
                        text: Math.round(ambientSlider.value)
                        color: flyout.txtDim
                        font.pixelSize: 14
                        font.bold: true
                    }
                }

                SettingRow {
                    visible: controller.hasAmbient && flyout.mode === "ambient"
                    glyphPath: flyout.icons.voice
                    label: "Focus on Voice"
                    FlyoutSwitch {
                        confirmedChecked: controller.focusOnVoice
                        onToggled: controller.setAmbient(controller.ambientLevel, checked)
                    }
                }

                Divider { visible: controller.hasEqualizer || controller.hasDsee || controller.hasSpeakToChat }

                SettingRow {
                    visible: controller.hasEqualizer
                    glyphPath: flyout.icons.sliders
                    label: "Equalizer"
                    ComboBox {
                        id: eqCombo
                        width: 160
                        height: 32
                        model: flyout.eqPresets
                        textRole: "name"
                        currentIndex: {
                            for (var i = 0; i < flyout.eqPresets.length; ++i)
                                if (flyout.eqPresets[i].id === controller.equalizerPreset) return i
                            return -1
                        }
                        displayText: currentIndex >= 0 ? flyout.eqPresets[currentIndex].name : controller.equalizerPresetName
                        onActivated: function(index) { controller.setEqualizerPreset(flyout.eqPresets[index].id) }

                        background: Rectangle {
                            radius: 8
                            color: eqCombo.hovered ? flyout.lineHi : flyout.surfaceHi
                            border.width: 1
                            border.color: eqCombo.popup.visible ? flyout.accent : flyout.lineHi
                        }
                        contentItem: Text {
                            leftPadding: 12
                            rightPadding: 34
                            verticalAlignment: Text.AlignVCenter
                            text: eqCombo.displayText
                            color: flyout.txt
                            font.pixelSize: 14
                            elide: Text.ElideRight
                        }
                        indicator: Rectangle {
                            x: eqCombo.width - width - 5
                            y: (eqCombo.height - height) / 2
                            width: 22; height: 22; radius: 6
                            color: flyout.accentSoft
                            Glyph { anchors.centerIn: parent; path: flyout.icons.chevrons; size: 14; weight: 2; color: flyout.bg }
                        }
                        delegate: ItemDelegate {
                            id: eqItem
                            required property var modelData
                            required property int index
                            width: eqCombo.width
                            height: 30
                            highlighted: eqCombo.highlightedIndex === index
                            contentItem: Text {
                                text: eqItem.modelData.name
                                color: eqCombo.currentIndex === eqItem.index ? flyout.accentSoft : flyout.txt
                                font.pixelSize: 13
                                font.bold: eqCombo.currentIndex === eqItem.index
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                radius: 6
                                color: eqItem.highlighted ? flyout.surfaceHi : "transparent"
                            }
                        }
                        popup: Popup {
                            y: eqCombo.height + 4
                            width: eqCombo.width
                            implicitHeight: Math.min(contentItem.implicitHeight + 8, 260)
                            padding: 4
                            contentItem: ListView {
                                clip: true
                                implicitHeight: contentHeight
                                model: eqCombo.popup.visible ? eqCombo.delegateModel : null
                                currentIndex: eqCombo.highlightedIndex
                                ScrollIndicator.vertical: ScrollIndicator {}
                            }
                            background: Rectangle {
                                radius: 10
                                color: flyout.surfaceSunk
                                border.width: 1
                                border.color: flyout.lineHi
                            }
                        }
                    }
                }

                SettingRow {
                    visible: controller.hasDsee
                    glyphPath: flyout.icons.sparkle
                    label: controller.dseeName
                    FlyoutSwitch {
                        confirmedChecked: controller.dsee
                        onToggled: controller.setDsee(checked)
                    }
                }

                SettingRow {
                    visible: controller.hasSpeakToChat
                    glyphPath: flyout.icons.chat
                    label: "Speak-to-Chat"
                    FlyoutSwitch {
                        confirmedChecked: controller.speakToChat
                        onToggled: controller.setSpeakToChat(checked)
                    }
                }

                // Scenes: one click sets several things at once.
                Divider { visible: controller.hasAnc || controller.hasAmbient }
                Text {
                    visible: controller.hasAnc || controller.hasAmbient
                    text: "SCENES"
                    color: flyout.txtFaint
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 1.2
                    Layout.bottomMargin: 6
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    visible: controller.hasAnc || controller.hasAmbient

                    SceneChip {
                        visible: controller.hasAnc
                        glyphPath: flyout.icons.focus
                        label: "Deep Focus"
                        current: flyout.mode === "cancelling" && !(controller.hasSpeakToChat && controller.speakToChat)
                        onClicked: {
                            controller.setAnc(true)
                            if (controller.hasSpeakToChat && controller.speakToChat)
                                controller.setSpeakToChat(false)
                        }
                    }
                    SceneChip {
                        visible: controller.hasAmbient
                        glyphPath: flyout.icons.walk
                        label: "Out & About"
                        current: flyout.mode === "ambient" && controller.ambientLevel === 14 && !controller.focusOnVoice
                        onClicked: controller.setAmbient(14, false)
                    }
                    SceneChip {
                        visible: controller.hasAmbient
                        glyphPath: flyout.icons.people
                        label: "Conversation"
                        current: flyout.mode === "ambient" && controller.ambientLevel === 20 && controller.focusOnVoice
                        onClicked: controller.setAmbient(20, true)
                    }
                }
            }

            Divider { Layout.topMargin: 10 }

            RowLayout {
                Layout.fillWidth: true
                FooterLink {
                    glyphPath: flyout.icons.settings
                    label: "Open Sony Device Center"
                    onClicked: tray.showMainWindow()
                }
                Item { Layout.fillWidth: true }
                FooterLink {
                    glyphPath: flyout.icons.power
                    label: "Quit"
                    onClicked: Qt.quit()
                }
            }
        }
    }
}
