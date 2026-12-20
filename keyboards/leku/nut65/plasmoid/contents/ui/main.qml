import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.components as PlasmaComponents3
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.plasmoid
import org.kde.plasma.plasma5support as Plasma5Support

PlasmoidItem {
    id: root

    readonly property string helperPath: {
        const url = Qt.resolvedUrl("../code/nut65_hid.py").toString();
        return url.startsWith("file://") ? url.slice(7) : url;
    }

    property bool connected: false
    property bool loading: true
    property string transport: ""
    property string errorKind: ""
    property bool hidBpfMissing: false
    property bool hidBpfWarningDismissed: false

    property bool batterySupported: false
    property int batteryPercent: 0
    property bool batteryCharging: false
    property bool batteryFull: false

    property int blBrightness: 255
    property int blEffect: 1
    property int blSpeed: 128
    property int blHue: 0
    property int blSat: 255

    property int lbBrightness: 96
    property int lbEffect: 4
    property int lbSpeed: 128
    property int lbHue: 0
    property int lbSat: 255

    property int sleepTimeout: 3
    property bool lowLatency: false
    property bool indicatorLeds: true

    // Command coalescing queue so get/set never overlap on /dev/hidraw
    property bool busyGet: false
    property bool busySet: false
    property bool pendingRefresh: false
    property var pendingSets: ({})
    property int cmdCounter: 0

    readonly property var backlightEffects: [
        "All Off",
        "Solid Color",
        "Alphas Mods",
        "Gradient Up Down",
        "Gradient Left Right",
        "Breathing",
        "Band Sat",
        "Band Val",
        "Band Pinwheel Sat",
        "Band Pinwheel Val",
        "Band Spiral Sat",
        "Band Spiral Val",
        "Cycle All",
        "Cycle Left Right",
        "Cycle Up Down",
        "Rainbow Moving Chevron",
        "Cycle Out In",
        "Cycle Out In Dual",
        "Cycle Pinwheel",
        "Cycle Spiral",
        "Dual Beacon",
        "Rainbow Beacon",
        "Rainbow Pinwheels",
        "Raindrops",
        "Jellybean Raindrops",
        "Hue Breathing",
        "Hue Pendulum",
        "Hue Wave",
        "Pixel Rain",
        "Pixel Flow",
        "Pixel Fractal",
        "Typing Heatmap",
        "Digital Rain",
        "Solid Reactive Simple",
        "Solid Reactive",
        "Solid Reactive Wide",
        "Solid Reactive Multiwide",
        "Solid Reactive Cross",
        "Solid Reactive Multicross",
        "Solid Reactive Nexus",
        "Solid Reactive Multinexus",
        "Splash",
        "Multisplash",
        "Solid Splash",
        "Solid Multisplash"
    ]

    readonly property var lightbarEffects: [
        "Off",
        "Solid Color",
        "Breathing",
        "Color Cycle",
        "Rainbow Wave (L → R)",
        "Rainbow Wave (R → L)",
        "Rainbow Center-Out",
        "Sync with Backlight"
    ]

    readonly property var sleepTimeoutLabels: [
        "Never",
        "1 Minute",
        "3 Minutes",
        "5 Minutes",
        "10 Minutes",
        "20 Minutes",
        "30 Minutes"
    ]

    readonly property bool blColorEnabled: blEffect !== 0 && blEffect !== 24 && blEffect !== 28 && blEffect !== 29 && blEffect !== 32
    readonly property bool blSpeedEnabled: blEffect !== 0 && blEffect !== 1
    readonly property bool lbColorEnabled: lbEffect >= 1 && lbEffect <= 6
    readonly property bool lbSpeedEnabled: lbEffect >= 2 && lbEffect <= 6

    function qmkHsToColor(h, s) {
        return Qt.hsva(Math.max(0, Math.min(255, h)) / 255.0,
                       Math.max(0, Math.min(255, s)) / 255.0,
                       1.0,
                       1.0);
    }

    function colorToQmkHs(c) {
        const hue = c.hsvHue < 0 ? 0 : Math.round(c.hsvHue * 255) % 256;
        const sat = Math.round(Math.max(0, Math.min(1, c.hsvSaturation)) * 255);
        return { h: hue, s: sat };
    }

    function pct(val) {
        return Math.round((val / 255.0) * 100) + "%";
    }

    readonly property bool batteryDisconnected: batterySupported && batteryCharging && batteryFull && batteryPercent === 0

    function batteryIconName() {
        if (!batterySupported) {
            return "";
        }
        if (batteryDisconnected) {
            return "battery-missing";
        }
        const step = Math.min(100, Math.max(0, Math.round(batteryPercent / 10) * 10));
        const padded = step < 10 ? "000" : (step < 100 ? "0" + step : "100");
        return "battery-" + padded + (batteryCharging ? "-charging" : "");
    }

    function batteryShortText() {
        if (!batterySupported) {
            return "";
        }
        if (batteryDisconnected) {
            return i18n("AC");
        }
        return batteryPercent + "%";
    }

    function batteryTooltipText() {
        if (!batterySupported) {
            return "";
        }
        if (batteryDisconnected) {
            return i18n("Battery disconnected (USB power)");
        }
        if (batteryCharging && batteryFull) {
            return i18n("Battery %1% (Fully charged)", batteryPercent);
        }
        if (batteryCharging) {
            return i18n("Battery %1% (Charging)", batteryPercent);
        }
        return i18n("Battery %1%", batteryPercent);
    }

    function shellQuote(str) {
        return "'" + str.replace(/'/g, "'\\''") + "'";
    }

    function refreshState() {
        if (busyGet) {
            return;
        }
        if (busySet) {
            pendingRefresh = true;
            loading = true;
            return;
        }
        pendingRefresh = false;
        busyGet = true;
        loading = true;
        cmdCounter += 1;
        const cmd = "python3 " + shellQuote(helperPath) + " get #id=" + cmdCounter;
        getSource.connectSource(cmd);
    }

    function enqueueSet(key, args, save) {
        pendingSets[key] = { args: args, save: !!save };
        flushNextSet();
    }

    function flushNextSet() {
        if (busySet || busyGet) {
            return;
        }
        const keys = Object.keys(pendingSets);
        if (keys.length === 0) {
            return;
        }
        const key = keys[0];
        const item = pendingSets[key];
        delete pendingSets[key];

        busySet = true;
        cmdCounter += 1;
        let cmd = "python3 " + shellQuote(helperPath) + " set " + key + " " + item.args.join(" ");
        if (item.save) {
            cmd += " --save";
        }
        cmd += " #id=" + cmdCounter;
        setSource.connectSource(cmd);
    }

    Plasmoid.icon: "input-keyboard-symbolic"
    Plasmoid.status: connected ? PlasmaCore.Types.ActiveStatus : PlasmaCore.Types.PassiveStatus
    hideOnWindowDeactivate: !blColorDialog.visible && !lbColorDialog.visible

    toolTipMainText: i18n("NUT65 Keyboard")
    toolTipSubText: {
        if (!connected) {
            return i18n("Disconnected");
        }
        let parts = [transport];
        if (batterySupported) {
            if (batteryDisconnected) {
                parts.push(i18n("USB Power"));
            } else if (batteryCharging && batteryFull) {
                parts.push(i18n("%1% (Full)", batteryPercent));
            } else if (batteryCharging) {
                parts.push(i18n("%1% (Charging)", batteryPercent));
            } else {
                parts.push(batteryPercent + "%");
            }
        }
        parts.push(i18n("Backlight %1", pct(blBrightness)));
        parts.push(i18n("Light Bar %1", pct(lbBrightness)));
        return parts.join(" • ");
    }

    switchWidth: Kirigami.Units.gridUnit * 16
    switchHeight: Kirigami.Units.gridUnit * 18

    compactRepresentation: CompactRepresentation {}

    onExpandedChanged: {
        if (expanded) {
            refreshState();
        }
    }

    Component.onCompleted: {
        refreshState();
    }

    Plasma5Support.DataSource {
        id: getSource
        engine: "executable"
        connectedSources: []
        onNewData: function(sourceName, data) {
            disconnectSource(sourceName);
            root.busyGet = false;
            root.loading = false;

            const stdout = (data["stdout"] || "").trim();
            if (!stdout) {
                root.connected = false;
                root.errorKind = "disconnected";
                root.flushNextSet();
                return;
            }
            try {
                const res = JSON.parse(stdout);
                if (res.connected) {
                    const p = root.pendingSets;
                    root.connected = true;
                    root.errorKind = "";
                    root.transport = res.transport || "";
                    root.hidBpfMissing = !!res.hidBpfMissing;
                    if (!root.hidBpfMissing) {
                        root.hidBpfWarningDismissed = false;
                    }
                    if (res.battery) {
                        root.batterySupported = true;
                        root.batteryPercent = res.battery.percent;
                        root.batteryCharging = !!res.battery.charging;
                        root.batteryFull = !!res.battery.full;
                    } else {
                        root.batterySupported = false;
                    }
                    // QMK VIA uses scale8(255, 160) = 159 -> GET returns 253 as its 100% max
                    if (!("bl_brightness" in p)) {
                        root.blBrightness = res.backlight.brightness >= 253 ? 255 : res.backlight.brightness;
                    }
                    if (!("bl_effect" in p)) {
                        root.blEffect = res.backlight.effect;
                    }
                    if (!("bl_speed" in p)) {
                        root.blSpeed = res.backlight.speed;
                    }
                    if (!("bl_color" in p)) {
                        root.blHue = res.backlight.hue;
                        root.blSat = res.backlight.sat;
                    }
                    if (!("lb_brightness" in p)) {
                        root.lbBrightness = res.lightbar.brightness;
                    }
                    if (!("lb_effect" in p)) {
                        root.lbEffect = res.lightbar.effect;
                    }
                    if (!("lb_speed" in p)) {
                        root.lbSpeed = res.lightbar.speed;
                    }
                    if (!("lb_color" in p)) {
                        root.lbHue = res.lightbar.hue;
                        root.lbSat = res.lightbar.sat;
                    }
                    // Firmware value 7 is "Default (5 Minutes)", map to 3 ("5 Minutes")
                    if (!("sleep_timeout" in p)) {
                        root.sleepTimeout = res.sleepTimeout === 7 ? 3 : Math.max(0, Math.min(6, res.sleepTimeout));
                    }
                    if (!("low_latency" in p)) {
                        root.lowLatency = !!res.lowLatency;
                    }
                    if (!("indicator_leds" in p)) {
                        root.indicatorLeds = res.indicatorLeds !== false;
                    }
                } else {
                    root.connected = false;
                    root.errorKind = res.error || "disconnected";
                }
            } catch (e) {
                root.connected = false;
                root.errorKind = "parse";
            }
            root.flushNextSet();
        }
    }

    Plasma5Support.DataSource {
        id: setSource
        engine: "executable"
        connectedSources: []
        onNewData: function(sourceName, data) {
            disconnectSource(sourceName);
            root.busySet = false;
            const stdout = (data["stdout"] || "").trim();
            if (stdout) {
                try {
                    const res = JSON.parse(stdout);
                    if (res.connected === false) {
                        root.connected = false;
                        root.errorKind = res.error || "disconnected";
                    }
                } catch (e) {
                    // ignore transient parse error
                }
            }
            if (Object.keys(root.pendingSets).length > 0) {
                root.flushNextSet();
            } else if (root.pendingRefresh) {
                root.refreshState();
            }
        }
    }

    // Persist Backlight slider edits made via mouse wheel or keyboard arrows
    Timer {
        id: blBrightnessSaveTimer
        interval: 500
        repeat: false
        onTriggered: root.enqueueSet("bl_brightness", [root.blBrightness], true)
    }

    Timer {
        id: blSpeedSaveTimer
        interval: 500
        repeat: false
        onTriggered: root.enqueueSet("bl_speed", [root.blSpeed], true)
    }

    ColorDialog {
        id: blColorDialog
        title: i18n("Key Backlight Color")
        onAccepted: {
            const hs = root.colorToQmkHs(selectedColor);
            root.blHue = hs.h;
            root.blSat = hs.s;
            root.enqueueSet("bl_color", [hs.h, hs.s], true);
        }
    }

    ColorDialog {
        id: lbColorDialog
        title: i18n("Front Light Bar Color")
        onAccepted: {
            const hs = root.colorToQmkHs(selectedColor);
            root.lbHue = hs.h;
            root.lbSat = hs.s;
            root.enqueueSet("lb_color", [hs.h, hs.s], true);
        }
    }

    fullRepresentation: PlasmaExtras.Representation {
        id: fullRep

        Layout.minimumWidth: Kirigami.Units.gridUnit * 19
        Layout.minimumHeight: Kirigami.Units.gridUnit * 18
        Layout.preferredWidth: Kirigami.Units.gridUnit * 21
        Layout.preferredHeight: root.connected
            ? (controlsColumn.implicitHeight + Kirigami.Units.largeSpacing * 4 + headerItem.implicitHeight)
            : Kirigami.Units.gridUnit * 18

        collapseMarginsHint: true

        header: PlasmaExtras.PlasmoidHeading {
            id: headerItem
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing

                Kirigami.Icon {
                    source: "input-keyboard"
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                }

                Kirigami.Heading {
                    level: 4
                    text: i18n("NUT65")
                    elide: Text.ElideRight
                }

                PlasmaComponents3.Label {
                    visible: root.connected && root.transport.length > 0
                    text: root.transport
                    font: Kirigami.Theme.smallFont
                    opacity: 0.65
                    Layout.fillWidth: true
                }

                Item {
                    visible: !(root.connected && root.transport.length > 0)
                    Layout.fillWidth: true
                }

                RowLayout {
                    visible: root.connected && root.batterySupported
                    spacing: Math.round(Kirigami.Units.smallSpacing / 2)

                    Kirigami.Icon {
                        source: root.batteryIconName()
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    }

                    PlasmaComponents3.Label {
                        text: root.batteryShortText()
                        font: Kirigami.Theme.smallFont
                        color: (!root.batteryCharging && !root.batteryDisconnected && root.batteryPercent <= 15)
                            ? Kirigami.Theme.negativeTextColor
                            : Kirigami.Theme.textColor
                        opacity: 0.85
                    }

                    HoverHandler {
                        id: batteryHover
                    }

                    PlasmaComponents3.ToolTip.text: root.batteryTooltipText()
                    PlasmaComponents3.ToolTip.visible: batteryHover.hovered
                    PlasmaComponents3.ToolTip.delay: Kirigami.Units.toolTipDelay
                }

                PlasmaComponents3.ToolButton {
                    icon.name: "view-refresh"
                    enabled: !root.busyGet
                    display: PlasmaComponents3.AbstractButton.IconOnly
                    text: i18n("Refresh")
                    PlasmaComponents3.ToolTip.text: text
                    PlasmaComponents3.ToolTip.visible: hovered
                    PlasmaComponents3.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: root.refreshState()
                }
            }
        }

        contentItem: Item {
            PlasmaExtras.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.largeSpacing * 4
                visible: !root.connected && !root.loading
                iconName: root.errorKind === "permission" ? "dialog-password" : "input-keyboard"
                text: root.errorKind === "permission"
                    ? i18n("HID Permission Required")
                    : i18n("NUT65 Not Connected")
                explanation: root.errorKind === "permission"
                    ? i18n("Grant your user read/write access to the keyboard's /dev/hidraw device via udev.")
                    : i18n("Wake the keyboard or connect it via USB or the 2.4G dongle.")
                helpfulAction: Kirigami.Action {
                    icon.name: "view-refresh"
                    text: i18n("Retry")
                    onTriggered: root.refreshState()
                }
            }

            PlasmaComponents3.BusyIndicator {
                anchors.centerIn: parent
                visible: !root.connected && root.loading
                running: visible
            }

            PlasmaComponents3.ScrollView {
                anchors.fill: parent
                visible: root.connected
                contentWidth: availableWidth

                ColumnLayout {
                    id: controlsColumn
                    width: parent.width
                    spacing: Kirigami.Units.largeSpacing

                    Kirigami.InlineMessage {
                        id: hidBpfWarning
                        Layout.fillWidth: true
                        Layout.topMargin: Kirigami.Units.largeSpacing
                        Layout.leftMargin: Kirigami.Units.largeSpacing
                        Layout.rightMargin: Kirigami.Units.largeSpacing
                        type: Kirigami.MessageType.Warning
                        showCloseButton: true
                        text: i18n("2.4G NKRO HID-BPF fix not detected; keys beyond 6-key rollover will be dropped.")

                        Binding {
                            target: hidBpfWarning
                            property: "visible"
                            value: root.transport === "2.4G" && root.hidBpfMissing && !root.hidBpfWarningDismissed
                        }

                        onVisibleChanged: {
                            if (!visible && root.expanded && root.connected && root.hidBpfMissing && root.transport === "2.4G") {
                                root.hidBpfWarningDismissed = true;
                            }
                        }
                        actions: [
                            Kirigami.Action {
                                icon.name: "help-about"
                                text: i18n("Setup Guide")
                                onTriggered: Qt.openUrlExternally("https://github.com/d-avery/qmk-firmware-nut65-turbo/blob/main/keyboards/leku/nut65/readme.md#linux-24g-nkro-fix-hid-bpf")
                            }
                        ]
                    }

                    // --- Section 1: Key Backlight ---
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: hidBpfWarning.visible ? 0 : Kirigami.Units.largeSpacing
                        Layout.leftMargin: Kirigami.Units.largeSpacing
                        Layout.rightMargin: Kirigami.Units.largeSpacing
                        spacing: Kirigami.Units.smallSpacing

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            Kirigami.Icon {
                                source: "brightness-high"
                                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                            }

                            Kirigami.Heading {
                                level: 5
                                text: i18n("Key Backlight")
                                Layout.fillWidth: true
                            }

                            PlasmaComponents3.Label {
                                text: root.pct(blSlider.value)
                                opacity: 0.75
                                font.features: ({ "tnum": 1 })
                            }
                        }

                        PlasmaComponents3.Slider {
                            id: blSlider
                            Layout.fillWidth: true
                            from: 0
                            to: 255
                            stepSize: 1
                            enabled: root.blEffect !== 0

                            Binding {
                                target: blSlider
                                property: "value"
                                value: root.blBrightness
                                when: !blSlider.pressed
                            }

                            onMoved: {
                                const v = Math.round(value);
                                root.blBrightness = v;
                                root.enqueueSet("bl_brightness", [v], false);
                                if (!pressed) {
                                    blBrightnessSaveTimer.restart();
                                }
                            }
                            onPressedChanged: {
                                blBrightnessSaveTimer.stop();
                                if (!pressed) {
                                    const v = Math.round(value);
                                    root.blBrightness = v;
                                    root.enqueueSet("bl_brightness", [v], true);
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            PlasmaComponents3.ComboBox {
                                id: blEffectCombo
                                Layout.fillWidth: true
                                model: root.backlightEffects

                                Binding {
                                    target: blEffectCombo
                                    property: "currentIndex"
                                    value: Math.max(0, Math.min(root.backlightEffects.length - 1, root.blEffect))
                                }

                                onActivated: function(index) {
                                    root.blEffect = index;
                                    root.enqueueSet("bl_effect", [index], true);
                                }
                            }

                            ColorSwatchButton {
                                enabled: root.blColorEnabled
                                swatchColor: root.qmkHsToColor(root.blHue, root.blSat)
                                toolTipText: enabled
                                    ? i18n("Choose key backlight color")
                                    : i18n("Current effect does not use a custom color")
                                onClicked: {
                                    blColorDialog.selectedColor = swatchColor;
                                    blColorDialog.open();
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing
                            enabled: root.blSpeedEnabled
                            opacity: enabled ? 1.0 : 0.45

                            PlasmaComponents3.Label {
                                text: i18n("Speed")
                                font: Kirigami.Theme.smallFont
                                opacity: 0.75
                            }

                            PlasmaComponents3.Slider {
                                id: blSpeedSlider
                                Layout.fillWidth: true
                                from: 0
                                to: 255
                                stepSize: 1

                                Binding {
                                    target: blSpeedSlider
                                    property: "value"
                                    value: root.blSpeed
                                    when: !blSpeedSlider.pressed
                                }

                                onMoved: {
                                    const v = Math.round(value);
                                    root.blSpeed = v;
                                    root.enqueueSet("bl_speed", [v], false);
                                    if (!pressed) {
                                        blSpeedSaveTimer.restart();
                                    }
                                }
                                onPressedChanged: {
                                    blSpeedSaveTimer.stop();
                                    if (!pressed) {
                                        const v = Math.round(value);
                                        root.blSpeed = v;
                                        root.enqueueSet("bl_speed", [v], true);
                                    }
                                }
                            }

                            PlasmaComponents3.Label {
                                text: root.pct(blSpeedSlider.value)
                                font: Kirigami.Theme.smallFont
                                opacity: 0.75
                                Layout.minimumWidth: Kirigami.Units.gridUnit * 2.2
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }

                    Kirigami.Separator {
                        Layout.fillWidth: true
                        Layout.leftMargin: Kirigami.Units.largeSpacing
                        Layout.rightMargin: Kirigami.Units.largeSpacing
                    }

                    // --- Section 2: Front Light Bar ---
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Kirigami.Units.largeSpacing
                        Layout.rightMargin: Kirigami.Units.largeSpacing
                        spacing: Kirigami.Units.smallSpacing

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            Kirigami.Icon {
                                source: "color-management"
                                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                            }

                            Kirigami.Heading {
                                level: 5
                                text: i18n("Front Light Bar")
                                Layout.fillWidth: true
                            }

                            PlasmaComponents3.Label {
                                text: root.pct(lbSlider.value)
                                opacity: 0.75
                                font.features: ({ "tnum": 1 })
                            }
                        }

                        PlasmaComponents3.Slider {
                            id: lbSlider
                            Layout.fillWidth: true
                            from: 0
                            to: 255
                            stepSize: 1
                            enabled: root.lbEffect !== 0

                            Binding {
                                target: lbSlider
                                property: "value"
                                value: root.lbBrightness
                                when: !lbSlider.pressed
                            }

                            onMoved: {
                                const v = Math.round(value);
                                root.lbBrightness = v;
                                root.enqueueSet("lb_brightness", [v], false);
                            }
                            onPressedChanged: {
                                if (!pressed) {
                                    const v = Math.round(value);
                                    root.lbBrightness = v;
                                    root.enqueueSet("lb_brightness", [v], true);
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            PlasmaComponents3.ComboBox {
                                id: lbEffectCombo
                                Layout.fillWidth: true
                                model: root.lightbarEffects

                                Binding {
                                    target: lbEffectCombo
                                    property: "currentIndex"
                                    value: Math.max(0, Math.min(root.lightbarEffects.length - 1, root.lbEffect))
                                }

                                onActivated: function(index) {
                                    root.lbEffect = index;
                                    root.enqueueSet("lb_effect", [index], true);
                                }
                            }

                            ColorSwatchButton {
                                enabled: root.lbColorEnabled
                                swatchColor: root.qmkHsToColor(root.lbHue, root.lbSat)
                                toolTipText: enabled
                                    ? i18n("Choose front light bar color")
                                    : (root.lbEffect === 7
                                        ? i18n("Color is synced with key backlight")
                                        : i18n("Front light bar is off"))
                                onClicked: {
                                    lbColorDialog.selectedColor = swatchColor;
                                    lbColorDialog.open();
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing
                            enabled: root.lbSpeedEnabled
                            opacity: enabled ? 1.0 : 0.45

                            PlasmaComponents3.Label {
                                text: i18n("Speed")
                                font: Kirigami.Theme.smallFont
                                opacity: 0.75
                            }

                            PlasmaComponents3.Slider {
                                id: lbSpeedSlider
                                Layout.fillWidth: true
                                from: 0
                                to: 255
                                stepSize: 1

                                Binding {
                                    target: lbSpeedSlider
                                    property: "value"
                                    value: root.lbSpeed
                                    when: !lbSpeedSlider.pressed
                                }

                                onMoved: {
                                    const v = Math.round(value);
                                    root.lbSpeed = v;
                                    root.enqueueSet("lb_speed", [v], false);
                                }
                                onPressedChanged: {
                                    if (!pressed) {
                                        const v = Math.round(value);
                                        root.lbSpeed = v;
                                        root.enqueueSet("lb_speed", [v], true);
                                    }
                                }
                            }

                            PlasmaComponents3.Label {
                                text: root.pct(lbSpeedSlider.value)
                                font: Kirigami.Theme.smallFont
                                opacity: 0.75
                                Layout.minimumWidth: Kirigami.Units.gridUnit * 2.2
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }

                    Kirigami.Separator {
                        Layout.fillWidth: true
                        Layout.leftMargin: Kirigami.Units.largeSpacing
                        Layout.rightMargin: Kirigami.Units.largeSpacing
                    }

                    // --- Section 3: Keyboard Settings ---
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Kirigami.Units.largeSpacing
                        Layout.rightMargin: Kirigami.Units.largeSpacing
                        Layout.bottomMargin: Kirigami.Units.largeSpacing
                        spacing: Kirigami.Units.smallSpacing

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            PlasmaComponents3.Label {
                                text: i18n("Sleep Timeout")
                                Layout.fillWidth: true
                            }

                            PlasmaComponents3.ComboBox {
                                id: sleepCombo
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 8
                                model: root.sleepTimeoutLabels

                                Binding {
                                    target: sleepCombo
                                    property: "currentIndex"
                                    value: Math.max(0, Math.min(root.sleepTimeoutLabels.length - 1, root.sleepTimeout))
                                }

                                onActivated: function(index) {
                                    root.sleepTimeout = index;
                                    root.enqueueSet("sleep_timeout", [index], true);
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            PlasmaComponents3.Label {
                                text: i18n("Low-Latency Mode (1 ms)")
                                Layout.fillWidth: true
                            }

                            PlasmaComponents3.Switch {
                                id: lowLatencySwitch

                                Binding {
                                    target: lowLatencySwitch
                                    property: "checked"
                                    value: root.lowLatency
                                }

                                onToggled: {
                                    root.lowLatency = checked;
                                    root.enqueueSet("low_latency", [checked ? 1 : 0], true);
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            PlasmaComponents3.Label {
                                text: i18n("Charging / Battery LED")
                                Layout.fillWidth: true
                            }

                            PlasmaComponents3.Switch {
                                id: indicatorLedsSwitch

                                Binding {
                                    target: indicatorLedsSwitch
                                    property: "checked"
                                    value: root.indicatorLeds
                                }

                                onToggled: {
                                    root.indicatorLeds = checked;
                                    root.enqueueSet("indicator_leds", [checked ? 1 : 0], true);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
