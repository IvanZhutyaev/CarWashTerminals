import QtQuick 2.4
import QtQuick.Controls 2.5
import IPS4MCO 1.0
import QtQuick.Layouts 1.15
import "../single"

Item {
    id: root
    objectName: "sbpScreen"
    width: Constants.width
    height: Constants.height
    property int selectedAmount: 0
    property string qrUrl: ""
    property bool isProcessing: false

    Rectangle {
        anchors.fill: parent
        color: color_cfg.background

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 20

            Label {
                Layout.fillWidth: true
                text: "ОПЛАТА ЧЕРЕЗ СБП"
                font.pixelSize: 48
                font.family: Constants.fontFamily
                font.weight: Font.ExtraBold
                color: color_cfg.first
                horizontalAlignment: Text.AlignHCenter
            }

            Label {
                Layout.fillWidth: true
                text: "Сумма: " + selectedAmount + " ₽"
                font.pixelSize: 36
                font.family: Constants.fontFamily
                color: color_cfg.first
                horizontalAlignment: Text.AlignHCenter
            }

            Label {
                Layout.fillWidth: true
                text: "ОТСКАНИРУЙТЕ QR-КОД"
                font.pixelSize: 36
                font.family: Constants.fontFamily
                font.weight: Font.Bold
                color: color_cfg.second
                horizontalAlignment: Text.AlignHCenter
            }

            BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                running: isProcessing
                visible: isProcessing
            }

            Image {
                id: qrCode
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 300
                Layout.preferredHeight: 300
                visible: !isProcessing && qrUrl !== ""
                source: qrUrl ? "image://qr/" + encodeURIComponent(qrUrl) : ""
            }

            NewStyledButton {
                Layout.alignment: Qt.AlignHCenter
                buttonText: "НАЗАД"
                width: 400
                height: 100
                onClicked: {
                    window.popScreen()
                }
            }
        }
    }

    onVisibleChanged: {
        qrUrl = ""
        isProcessing = visible && selectedAmount > 0
        if (isProcessing)
            payments.startSbp(selectedAmount)
        else {
            payments.leave()
            errorDialog.close()
        }
    }

    Connections {
        target: payments
        function onConfirmationReady(url) {
            if (!root.visible)
                return
            root.qrUrl = url
            root.isProcessing = false
        }
        function onFinished(succeeded) {
            if (!root.visible)
                return
            window.popScreen()
        }
        function onFailed(message) {
            if (!root.visible)
                return
            root.qrUrl = ""
            root.isProcessing = false
            errorDialog.text = message
            errorDialog.open()
        }
    }

    Dialog {
        id: errorDialog
        title: "Ошибка"
        width: Math.min(480, root.width)
        anchors.centerIn: parent
        modal: true
        property alias text: errorText.text
        standardButtons: Dialog.Ok

        contentItem: Label {
            id: errorText
            wrapMode: Text.WordWrap
        }
    }
}
