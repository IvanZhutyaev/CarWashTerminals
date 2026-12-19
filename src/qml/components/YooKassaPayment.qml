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

    signal paymentCompleted()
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
            enabled: !isProcessing
            onClicked: {
                isProcessing = true
                yooKassa.createPayment(amount, description)
            }
        }

        Button {
            Layout.fillWidth: true
            Layout.preferredHeight: 50
            text: "Назад"
            enabled: !isProcessing
            onClicked: backClicked()
        }
    }

    onVisibleChanged: {
        if (!visible) {
            statusTimer.stop()
            paymentId = ""
            isProcessing = false
        }
    }

    Timer {
        id: statusTimer
        interval: 3000
        onTriggered: yooKassa.checkPaymentStatus(root.paymentId)
    }

    Connections {
        target: yooKassa
        enabled: root.visible && root.isProcessing

        function onPaymentCreated(paymentUrl, paymentId) {
            root.paymentId = paymentId
            if (!paymentUrl.startsWith("https://") || !Qt.openUrlExternally(paymentUrl)) {
                root.paymentId = ""
                root.isProcessing = false
                root.paymentFailed("Не удалось открыть страницу оплаты")
                return
            }
            statusTimer.restart()
        }

        function onPaymentStatusReceived(status, id) {
            if (!root.paymentId || id !== root.paymentId)
                return
            if (status !== "succeeded" && status !== "canceled") {
                statusTimer.restart()
                return
            }
            root.paymentId = ""
            root.isProcessing = false
            if (status === "succeeded")
                root.paymentCompleted()
            else
                root.paymentFailed("Платёж отменён")
        }

        function onErrorOccurred(message) {
            root.paymentId = ""
            root.isProcessing = false
            root.paymentFailed(message)
        }
    }
}
