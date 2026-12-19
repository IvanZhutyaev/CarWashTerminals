import QtQuick 2.4
import QtQuick.Controls 2.5
import IPS4MCO 1.0
import QtQuick.Layouts 1.15
import "../single"

Item {
    id: root
    width: Constants.width
    height: Constants.height
    property int selectedAmount: 0
    property string paymentId: ""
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
        paymentId = ""
        qrUrl = ""
        isProcessing = visible && selectedAmount > 0
        if (isProcessing)
            yooKassa.createPayment(selectedAmount, "Пополнение баланса через СБП")
        else
            errorDialog.close()
    }

    Timer {
        id: statusTimer
        interval: 3000
        onTriggered: yooKassa.checkPaymentStatus(root.paymentId)
    }

    onPaymentIdChanged: {
        if (paymentId)
            statusTimer.restart()
        else
            statusTimer.stop()
    }

    Connections {
        target: yooKassa
        enabled: root.visible

        function onPaymentCreated(paymentUrl, paymentId) {
            if (!root.isProcessing)
                return
            root.qrUrl = paymentUrl
            root.paymentId = paymentId
            root.isProcessing = false
        }

        function onPaymentStatusReceived(status, id) {
            if (!root.paymentId || id !== root.paymentId)
                return
            if (status === "succeeded" || status === "canceled") {
                root.paymentId = ""
                if (status === "succeeded")
                    backend.updateBalance(root.selectedAmount)
                window.popScreen()
            } else {
                statusTimer.restart()
            }
        }

        function onErrorOccurred(error) {
            root.paymentId = ""
            root.isProcessing = false
            errorDialog.text = error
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
