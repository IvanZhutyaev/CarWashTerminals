import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: root
    color: "#f5f5f5"
    property int amount: 0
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
                payments.startCard(amount)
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
        if (!visible && isProcessing) {
            payments.leave()
            isProcessing = false
        }
    }

    Connections {
        target: payments
        function onConfirmationReady(url) {
            if (!root.visible)
                return
            if (!url.startsWith("https://") || !Qt.openUrlExternally(url)) {
                payments.leave()
                root.isProcessing = false
                root.paymentFailed("Не удалось открыть страницу оплаты")
            }
        }
        function onFinished(succeeded) {
            if (!root.visible)
                return
            root.isProcessing = false
            if (succeeded)
                root.paymentCompleted()
            else
                root.paymentFailed("Платёж отменён")
        }
        function onFailed(message) {
            if (!root.visible)
                return
            root.isProcessing = false
            root.paymentFailed(message)
        }
    }
}
