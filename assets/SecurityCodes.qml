import bb.cascades 1.4

Sheet {
    id: securitySheet

    onClosed: {
        passwordField.text = ""
        keyField.text = ""
        securityCodes.reset()
    }

    Page {
        titleBar: TitleBar {
            title: qsTr("Backup codes")
            dismissAction: ActionItem {
                imageSource: "asset:///images/icons/caret-left.png"
                onTriggered: securitySheet.close()
            }
        }

        ScrollView {
            Container {
                leftPadding: ui.du(2.0)
                rightPadding: ui.du(2.0)
                topPadding: ui.du(2.0)
                bottomPadding: ui.du(2.0)

                Label {
                    visible: securityCodes.step == 0
                    multiline: true
                    text: qsTr("Enter your Discord password. Discord will e-mail you a verification key.")
                }
                TextField {
                    id: passwordField
                    visible: securityCodes.step == 0
                    hintText: qsTr("Password")
                    inputMode: TextFieldInputMode.Password
                }
                Button {
                    visible: securityCodes.step == 0
                    horizontalAlignment: HorizontalAlignment.Fill
                    enabled: !securityCodes.busy
                    text: qsTr("Send e-mail")
                    onClicked: {
                        securityCodes.requestEmail(passwordField.text)
                        passwordField.text = ""
                    }
                }

                Label {
                    visible: securityCodes.step == 1
                    multiline: true
                    text: qsTr("Check your e-mail (and spam folder), then enter the key from Discord. Keep this screen open.")
                }
                TextField {
                    id: keyField
                    visible: securityCodes.step == 1
                    hintText: qsTr("Verification key")
                }
                Button {
                    visible: securityCodes.step == 1
                    horizontalAlignment: HorizontalAlignment.Fill
                    enabled: !securityCodes.busy
                    text: qsTr("Show codes")
                    onClicked: securityCodes.submitKey(keyField.text)
                }
                Button {
                    visible: securityCodes.step == 1
                    horizontalAlignment: HorizontalAlignment.Fill
                    enabled: !securityCodes.busy
                    text: qsTr("Start over")
                    onClicked: {
                        keyField.text = ""
                        securityCodes.reset()
                    }
                }

                Label {
                    visible: securityCodes.step == 2
                    multiline: true
                    text: qsTr("Write these down now. Each code works once. They are not saved on this device.")
                }
                Label {
                    visible: securityCodes.step == 2
                    multiline: true
                    text: securityCodes.codes
                    textStyle.fontSize: FontSize.XLarge
                    textStyle.fontFamily: "monospace"
                }

                ActivityIndicator {
                    horizontalAlignment: HorizontalAlignment.Center
                    preferredHeight: ui.du(10.0)
                    visible: securityCodes.busy
                    running: securityCodes.busy
                }
                Label {
                    visible: securityCodes.error != ""
                    multiline: true
                    text: securityCodes.error
                    textStyle.color: Color.Red
                }
            }
        }
    }
}
