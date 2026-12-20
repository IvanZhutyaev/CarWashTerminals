import QtQuick 2.4
import QtQuick.Controls 2.5
import IPS4MCO 1.0

SessionForm {
    id: form
    readonly property int cbtn1_msk: 0x1
    readonly property int cbtn2_msk: 0x2
    readonly property int cbtn3_msk: 0x4
    readonly property int cbtn4_msk: 0x8
    readonly property int cbtn5_msk: 0xC
    readonly property int cbtn6_msk: 0x10
    readonly property int cbtn7_msk: 0x20
    readonly property int cbtn8_msk: 0x40
    readonly property int cbtn_pause_msk: 0x80
    signal resetButtons();

    onResetButtons: showPressed(cbtn_pause_msk)

    function selectButton(current_button) {
        if (isWaiting)
            return
        showPressed(current_button)
        backend.selectButtons(current_button)
    }

    function showPressed(current_button) {
        btn1.checked = current_button === cbtn1_msk
        btn2.checked = current_button === cbtn2_msk
        btn3.checked = current_button === cbtn3_msk
        btn4.checked = current_button === cbtn4_msk
        btn5.checked = current_button === cbtn5_msk
        btn6.checked = current_button === cbtn6_msk
        btn7.checked = current_button === cbtn7_msk
        btn8.checked = current_button === cbtn8_msk
        pause_btn_new.checked = current_button === cbtn_pause_msk
    }

    btn1.onClicked: {
        selectButton(cbtn1_msk);
    }
    btn2.onClicked: {
        selectButton(cbtn2_msk);
    }
    btn3.onClicked: {
        selectButton(cbtn3_msk);
    }
    btn4.onClicked: {
        selectButton(cbtn4_msk);
    }
    btn5.onClicked: {
        selectButton(cbtn5_msk);
    }
    btn6.onClicked: {
        selectButton(cbtn6_msk);
    }
    btn7.onClicked: {
        selectButton(cbtn7_msk);
    }
    btn8.onClicked: {
        selectButton(cbtn8_msk);
    }
    pause_btn_new.onClicked: {
        selectButton(cbtn_pause_msk);
    }

    Connections {
        target: backend
        function onSetUIConfig(config) {
            btn1.buttonText = config["ProgramName1"]
            btn2.buttonText = config["ProgramName2"]
            btn3.buttonText = config["ProgramName3"]
            btn4.buttonText = config["ProgramName4"]
            btn5.buttonText = config["ProgramName5"]
            btn6.buttonText = config["ProgramName6"]
            btn7.buttonText = config["ProgramName7"]
            btn8.buttonText = config["ProgramName8"]
        }

        function onSetPressedButtons(button) {
            form.showPressed(button)
        }
        function onShowSession(state) {
            selectButton(cbtn_pause_msk);
        }
    }
}
