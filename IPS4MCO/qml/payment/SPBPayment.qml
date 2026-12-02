import QtQuick 2.4
import QtQuick.Controls 2.5
import IPS4MCO 1.0
import QtQuick.Layouts 1.15

Item {
    id: root
    width: Constants.width
    height: Constants.height
    property int selectedAmount: 0
    property string paymentId: ""
    property string qrUrl: ""
    property bool isProcessing: false
    property bool paymentCredited: false
    property bool paymentCanceled: false
    property bool creditErrorShown: false
    property bool statusErrorShown: false

    onVisibleChanged: {
        if (visible && paymentId === "" && selectedAmount > 0) {
            isProcessing = true
            paymentCanceled = false
            creditErrorShown = false
            statusErrorShown = false
            yooKassa.createPayment(selectedAmount, "Пополнение баланса через СПБ", "sbp")
        } else if (!visible) {
            statusTimer.stop()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: color_cfg.background

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 20

            Label {
                Layout.fillWidth: true
                text: "ОПЛАТА ЧЕРЕЗ СПБ"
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
                text: "ОТСКАНИРУЙТЕ QR-КОД ТЕЛЕФОНОМ,\nЗАТЕМ ВЫБЕРИТЕ БАНК ДЛЯ ОПЛАТЫ"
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
                source: "image://qr/" + encodeURIComponent(qrUrl)
            }

            NewStyledButton {
                Layout.alignment: Qt.AlignHCenter
                buttonText: "НАЗАД"
                width: 400
                height: 100
                enabled: !isProcessing && (paymentId === "" || paymentCanceled)
                onClicked: {
                    paymentId = ""
                    qrUrl = ""
                    paymentCredited = false
                    paymentCanceled = false
                    window.popScreen()
                }
            }
        }
    }

    Timer {
        id: statusTimer
        interval: 3000
        repeat: true
        running: root.visible && paymentId !== "" && !paymentCredited && !paymentCanceled
        onTriggered: {
            yooKassa.checkPaymentStatus(paymentId)
        }
    }

    Connections {
        target: yooKassa
        enabled: root.visible

        function onPaymentCreated(paymentUrl, paymentId) {
            root.qrUrl = paymentUrl
            root.paymentId = paymentId
            isProcessing = false
        }

        function onPaymentStatusReceived(paymentId, status) {
            if (paymentId !== root.paymentId)
                return
            root.statusErrorShown = false
            if (status === "canceled") {
                statusTimer.stop()
                isProcessing = false
                paymentCanceled = true
                errorDialog.text = "Платеж отменен."
                errorDialog.open()
            }
        }

        function onErrorOccurred(error) {
            isProcessing = paymentId === ""
            if (!root.statusErrorShown) {
                root.statusErrorShown = true
                errorDialog.text = error
                errorDialog.open()
            }
        }
    }

    Connections {
        target: accountManager
        enabled: root.visible

        function onPaymentCreditFinished(paymentId, success, message) {
            if (paymentId !== root.paymentId)
                return
            if (success) {
                paymentCredited = true
                root.paymentId = ""
                root.qrUrl = ""
                window.popScreen()
            } else if (!root.creditErrorShown) {
                root.creditErrorShown = true
                errorDialog.text = message
                errorDialog.open()
            }
        }
    }

    Dialog {
        id: errorDialog
        title: "Ошибка"
        property alias text: errorText.text
        standardButtons: Dialog.Ok

        Label {
            id: errorText
            anchors.fill: parent
            wrapMode: Text.WordWrap
        }
    }
} 