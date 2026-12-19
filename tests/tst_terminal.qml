import QtQuick
import QtTest
import IPS4MCO 1.0

TestCase {
    name: "Terminal"
    when: windowShown

    // The real resource bundle runs without hardware, network or credentials.
    QtObject {
        id: backend
        property int balance: 0
        property string time: "00:00"
        function updateBalance(amount) { balance += amount }
        signal setUIConfig(var config)
        signal showInitialization(int state, string text)
        signal showError(int error, string text)
        signal showWaiting()
        signal showSession(int state)
        signal showQR()
        signal showCollection()
        signal showWallet(int state)
        signal setPressedButtons(int buttons)
    }
    QtObject {
        id: accountManager
        property bool isLoggedIn: false
        property string loginMessage: ""
        property string registrationMessage: ""
        property string currentBalance: "0"
        signal showPersonalAccount()
        signal hidePersonalAccount()
        signal loginStatus(bool success, string message)
        signal registrationStatus(bool success, string message)
    }
    QtObject {
        id: color_cfg
        property color background: "white"
        property color first: "blue"
        property color second: "green"
    }
    QtObject {
        id: yooKassa
        property int requests: 0
        property int amount: 0
        function createPayment(value, description) { requests++; amount = value }
        function checkPaymentStatus(id) { }
        signal paymentCreated(string paymentUrl, string paymentId)
        signal paymentStatusReceived(string status, string paymentId)
        signal errorOccurred(string message)
    }

    function test_navigation() {
        failOnWarning(/.*/)
        const component = Qt.createComponent("qrc:/main.qml")
        compare(component.status, Component.Ready, component.errorString())
        const app = createTemporaryObject(component, null)
        verify(app !== null)
        compare(app.currentPage, Constants.initialization)
        compare(yooKassa.requests, 0)
        backend.showWaiting()
        compare(app.currentPage, Constants.session)
        backend.showSession(1)
        backend.setPressedButtons(2)
        app.showRegistrationScreen()
        compare(app.currentPage, Constants.registration)
        app.showLoginScreen()
        compare(app.currentPage, Constants.login)
        app.popScreen()
        findChild(app.contentItem, "topUpButton").clicked()
        compare(app.currentPage, Constants.payment_method_selection)
        app.pushScreen("CashPayment", 100)
        compare(app.currentPage, Constants.cash_payment)
        app.pushScreen("CashlessPayment", 100)
        compare(app.currentPage, Constants.cashless_payment)
        compare(yooKassa.requests, 0)
        app.pushScreen("PaymentMethodSelection")
        findChild(app.contentItem, "sbpButton").clicked()
        findChild(app.contentItem, "amount200").clicked()
        compare(app.currentPage, Constants.spb_payment)
        compare(yooKassa.requests, 1)
        compare(yooKassa.amount, 200)
        yooKassa.paymentCreated("https://example.test/qr", "test-id")
        yooKassa.paymentStatusReceived("succeeded", "other-id")
        compare(backend.balance, 0)
        yooKassa.paymentStatusReceived("succeeded", "test-id")
        compare(app.currentPage, Constants.session)
        yooKassa.paymentStatusReceived("succeeded", "test-id")
        compare(backend.balance, 200)
        backend.showError(1, "")
        compare(app.currentPage, Constants.error)
        app.close()
    }
}
