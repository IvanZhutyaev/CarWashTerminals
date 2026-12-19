import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import IPS4MCO 1.0
import "qml/single"
import "qml/payment" as Payment


ApplicationWindow {
    id: window
    visible: true
    title: qsTr("IPS4MCO")
    flags: Qt.FramelessWindowHint | Qt.Window
    //visibility:  Qt.WindowFullScreen
    width: Constants.width
    height: Constants.height
    color: "#000000" // Set background color to black

    // Top header as seen in the new design
    RowLayout {
        id: topHeader
        width: parent.width
        height: 60 // Adjust height as needed
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        spacing: 10
        anchors.leftMargin: 20
        anchors.rightMargin: 20

        Text {
            text: "VoDA | Self Service"
            font.family: Constants.fontFamily
            font.pixelSize: 30
            font.weight: Font.ExtraBold
            color: "#FFFFFF"
            verticalAlignment: Text.AlignVCenter
            Layout.alignment: Qt.AlignVCenter
        }

        Item {
            Layout.fillWidth: true
        }

        Text {
            id: currentTimeText
            text: backend.time // Assuming backend.time provides the current time string (e.g., "23:00")
            font.family: Constants.fontFamily
            font.pixelSize: 30
            font.weight: Font.ExtraBold
            color: "#FFFFFF"
            verticalAlignment: Text.AlignVCenter
            Layout.alignment: Qt.AlignVCenter
        }
    }

    signal qmlSetButtons(buttons: int)
    signal qmlClerButtonStateQr()
    signal qmlClerButtonStateWallet()

    signal qmlSendPayment(value : int, back_screen : int)

    signal showRegistrationScreen()
    signal showLoginScreen()

    property bool isErrorColorCFG: false

    property int currentPage: Constants.initialization
    property int paymentAmount: 0

    function changePage(page) {
        currentPage = page
    }

    function pushScreen(screenName, amount = 0) {
        switch (screenName) {
        case "PaymentMethodSelection":
            paymentAmount = 0
            changePage(Constants.payment_method_selection)
            break
        case "SPBPayment":
        case "CashlessPayment":
        case "CashPayment":
            if (amount <= 0)
                return
            paymentAmount = amount
            if (screenName === "SPBPayment")
                changePage(Constants.spb_payment)
            else if (screenName === "CashlessPayment")
                changePage(Constants.cashless_payment)
            else
                changePage(Constants.cash_payment)
            break
        }
    }

    function popScreen() {
        changePage(Constants.session)
    }

    Connections {
        target: backend
        function onSetUIConfig(config) {
            window.title = config["Title"]
        }

        function onShowInitialization() {
            changePage(Constants.initialization)
        }

        function onShowError() {
            changePage(Constants.error)
        }

        function onShowWaiting() {
            p_session.isWaiting = true
            p_session.resetButtons()
            changePage(Constants.session)
        }

        function onShowSession() {
            p_session.isWaiting = false
            changePage(Constants.session)
        }

        function onShowQR() {
        }

        function onShowCollection() {
        }

        function onShowWallet() {
        }
    }

    Connections {
        target: window
        function onShowRegistrationScreen() {
            changePage(Constants.registration)
        }
        function onShowLoginScreen() {
            changePage(Constants.login)
        }
    }


    Item {
        anchors.fill: parent
        anchors.topMargin: topHeader.height

        Session {
            id: p_session
            anchors.fill: parent
            isWaiting: true
            visible: window.currentPage === Constants.session
        }
        Error {
            anchors.fill: parent
            visible: window.currentPage === Constants.error
        }
        Initialization {
            anchors.fill: parent
            visible: window.currentPage === Constants.initialization
        }
        RegistrationScreen {
            anchors.fill: parent
            visible: window.currentPage === Constants.registration
        }
        LoginScreen {
            anchors.fill: parent
            visible: window.currentPage === Constants.login
        }
        Payment.PaymentMethodSelection {
            anchors.fill: parent
            visible: window.currentPage === Constants.payment_method_selection
        }
        Payment.SPBPayment {
            anchors.fill: parent
            selectedAmount: window.paymentAmount
            visible: window.currentPage === Constants.spb_payment
        }
        Payment.CashPayment {
            anchors.fill: parent
            visible: window.currentPage === Constants.cash_payment
        }
        Payment.CashlessPayment {
            anchors.fill: parent
            selectedAmount: window.paymentAmount
            visible: window.currentPage === Constants.cashless_payment
        }
    }
}
