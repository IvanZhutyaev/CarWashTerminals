import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: root
    color: "#f5f5f5"
    property double amount: 0
    property string description: ""
    property string paymentId: ""
    property bool isProcessing: false
    property bool paymentCredited: false
    property bool creditErrorShown: false
    property bool statusErrorShown: false
    property bool active: true

    signal paymentCompleted(string paymentId)
    signal paymentFailed(string error)
    signal backClicked()

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 20

        Label {
            Layout.fillWidth: true
            text: "Оплата через ЮKassa"
            font.pixelSize: 24
            font.bold: true
            horizontalAlignment: Text.AlignHCenter
        }

        Label {
            Layout.fillWidth: true
            text: "Сумма: " + amount.toFixed(2) + " ₽"
            font.pixelSize: 18
            horizontalAlignment: Text.AlignHCenter
        }

        BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            running: isProcessing
            visible: isProcessing
        }

        Button {
            Layout.fillWidth: true
            Layout.preferredHeight: 50
            text: "Оплатить"
            enabled: !isProcessing && paymentId === ""
            onClicked: {
                root.paymentCredited = false
                root.creditErrorShown = false
                root.statusErrorShown = false
                isProcessing = true
                yooKassa.createPayment(amount, description, "bank_card")
            }
        }

        Button {
            Layout.fillWidth: true
            Layout.preferredHeight: 50
            text: "Назад"
            enabled: !isProcessing && paymentId === ""
            onClicked: backClicked()
        }
    }

    Connections {
        target: yooKassa
        enabled: root.active

        function onPaymentCreated(paymentUrl, paymentId) {
            root.paymentId = paymentId
            Qt.openUrlExternally(paymentUrl)
        }

        function onPaymentStatusReceived(paymentId, status) {
            if (paymentId !== root.paymentId)
                return
            root.statusErrorShown = false
            if (status === "canceled") {
                isProcessing = false
                root.paymentId = ""
                paymentFailed("Платеж отменен")
            }
        }

        function onErrorOccurred(message) {
            if (root.active && !root.statusErrorShown) {
                root.statusErrorShown = true
                isProcessing = root.paymentId !== ""
                paymentFailed(message)
            }
        }
    }

    Connections {
        target: accountManager
        enabled: root.active

        function onPaymentCreditFinished(paymentId, success, message) {
            if (paymentId !== root.paymentId)
                return
            if (success) {
                root.paymentCredited = true
                isProcessing = false
                paymentCompleted(paymentId)
                root.paymentId = ""
            } else if (!root.creditErrorShown) {
                root.creditErrorShown = true
                paymentFailed(message)
            }
        }
    }

    Timer {
        interval: 3000
        repeat: true
        running: root.active && root.paymentId !== "" && !root.paymentCredited
        onTriggered: yooKassa.checkPaymentStatus(root.paymentId)
    }
} 