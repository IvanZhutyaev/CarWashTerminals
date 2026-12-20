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
        function selectButtons(buttons) { }
        property string time: "00:00"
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
        id: color_cfg
        property color background: "white"
        property color first: "blue"
        property color second: "green"
    }
    function test_navigation() {
        failOnWarning(/.*/)
        const component = Qt.createComponent("qrc:/main.qml")
        compare(component.status, Component.Ready, component.errorString())
        const app = createTemporaryObject(component, null)
        verify(app !== null)
        compare(app.currentPage, Constants.initialization)
        compare(testGateway.requestCount(), 0)
        backend.showWaiting()
        compare(app.currentPage, Constants.session)
        backend.showSession(1)
        backend.setPressedButtons(2)
        app.pushScreen("SPBPayment", 100)
        compare(testGateway.requestCount(), 0)
        const sbp = findChild(app.contentItem, "sbpScreen")
        compare(sbp.isProcessing, false)
        app.popScreen()
        app.showRegistrationScreen()
        compare(app.currentPage, Constants.registration)
        accountManager.registerUser("+79990000001", "123456")
        app.showLoginScreen()
        compare(app.currentPage, Constants.login)
        accountManager.loginUser("+79990000001", "123456")
        verify(accountManager.isLoggedIn)
        app.popScreen()
        findChild(app.contentItem, "topUpButton").clicked()
        compare(app.currentPage, Constants.payment_method_selection)
        app.pushScreen("CashPayment", 100)
        compare(app.currentPage, Constants.cash_payment)
        app.pushScreen("CashlessPayment", 100)
        compare(app.currentPage, Constants.cashless_payment)
        compare(testGateway.requestCount(), 0)
        app.pushScreen("PaymentMethodSelection")
        findChild(app.contentItem, "sbpButton").clicked()
        findChild(app.contentItem, "amount200").clicked()
        compare(app.currentPage, Constants.spb_payment)
        compare(testGateway.requestCount(), 1)
        compare(testGateway.amount(), 200)
        testGateway.confirm()
        compare(sbp.qrUrl, "https://example.test/qr")
        testGateway.succeed("other-id")
        compare(accountManager.currentBalance, "0")
        testGateway.succeed("test-id")
        compare(app.currentPage, Constants.session)
        testGateway.succeed("test-id")
        compare(app.currentPage, Constants.session)
        compare(accountManager.currentBalance, "200")
        compare(accountManager.topUps.length, 1)
        compare(accountManager.topUps[0].amount, 200)
        backend.showError(1, "")
        compare(app.currentPage, Constants.error)
        app.close()
    }
}
