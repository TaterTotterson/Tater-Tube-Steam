import QtQuick

Rectangle {
    id: panel
    property string gameTitle: ""
    property real received: 0
    property real total: 0
    property real speed: 0
    property bool downloading: false
    property color primaryColor: "#fff4df"
    property color secondaryColor: "#b8ab98"
    property color accentColor: "#ffc15a"
    property string fontFamily: "sans-serif"
    property int frame: 0
    readonly property real fraction: total > 0 ? Math.max(0, Math.min(1, received / total)) : 0

    function bytes(value) {
        if (value < 1024 * 1024) return (value / 1024).toFixed(0) + " KB"
        if (value < 1024 * 1024 * 1024) return (value / (1024 * 1024)).toFixed(1) + " MB"
        return (value / (1024 * 1024 * 1024)).toFixed(2) + " GB"
    }

    color: "#ed17191b"
    radius: height * 0.065
    border.color: Qt.alpha(accentColor, 0.55)
    border.width: 2

    Column {
        anchors.centerIn: parent
        width: parent.width * 0.88
        spacing: panel.height * 0.045

        Text {
            width: parent.width
            text: panel.downloading ? "DOWNLOADING YOUR GAME" : "PREPARING YOUR GAME"
            color: panel.accentColor
            font.family: panel.fontFamily
            font.pixelSize: panel.height * 0.068
            horizontalAlignment: Text.AlignHCenter
        }
        Text {
            width: parent.width
            text: panel.gameTitle
            color: panel.primaryColor
            font.family: panel.fontFamily
            font.pixelSize: panel.height * 0.105
            font.bold: true
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            text: panel.total > 0 ? Math.floor(panel.fraction * 100) + "%"
                                 : panel.downloading ? "CHECKING GAME FILES..." : "BUILDING GAME DATA..."
            color: panel.primaryColor
            font.family: panel.fontFamily
            font.pixelSize: panel.height * (panel.total > 0 ? 0.14 : 0.065)
            horizontalAlignment: Text.AlignHCenter
        }
        Rectangle {
            width: parent.width
            height: panel.height * 0.036
            radius: height / 2
            color: Qt.alpha(panel.secondaryColor, 0.22)
            clip: true
            Rectangle {
                width: parent.width * (panel.total > 0 ? panel.fraction : 0.25)
                height: parent.height
                radius: height / 2
                color: panel.accentColor
                x: panel.total > 0 ? 0 : ((panel.frame % 40) / 39) * (parent.width + width) - width
            }
        }
        Text {
            width: parent.width
            text: panel.total > 0 ? panel.bytes(panel.received) + " / " + panel.bytes(panel.total)
                  + (panel.speed > 0 ? "   ·   " + panel.bytes(panel.speed) + "/s" : "")
                  : "FIRST RUN CAN TAKE A FEW MINUTES"
            color: panel.secondaryColor
            font.family: panel.fontFamily
            font.pixelSize: panel.height * 0.065
            horizontalAlignment: Text.AlignHCenter
        }
        Text {
            width: parent.width
            text: "HOME TO CANCEL"
            color: panel.accentColor
            font.family: panel.fontFamily
            font.pixelSize: panel.height * 0.06
            horizontalAlignment: Text.AlignHCenter
        }
    }
}
