import bb.cascades 1.4

// The header's menu button: a small bordered list under it.
Dialog {
    id: menu

    property int topInset: ui.du(12)
    property bool showMembers: true
    signal membersPicked
    signal searchPicked

    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        background: Color.create("#66000000")
        layout: DockLayout {}
        topPadding: menu.topInset
        rightPadding: ui.du(1)
        gestureHandlers: TapHandler {
            onTapped: {
                menu.close();
            }
        }

        // Outer container = the dark grey border.
        Container {
            horizontalAlignment: HorizontalAlignment.Right
            verticalAlignment: VerticalAlignment.Top
            preferredWidth: ui.du(44)
            background: Color.create("#4E5058")
            topPadding: 3
            bottomPadding: 3
            leftPadding: 3
            rightPadding: 3

            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                background: Color.create("#1E1F22")

                ChannelMenuRow {
                    visible: menu.showMembers
                    title: qsTr("Show Members")
                    icon: "asset:///images/icons/users.png"
                    onPicked: {
                        menu.close();
                        menu.membersPicked();
                    }
                }
                ChannelMenuRow {
                    title: qsTr("Search")
                    icon: "asset:///images/icons/action_icon_search.png"
                    onPicked: {
                        menu.close();
                        menu.searchPicked();
                    }
                }
            }
        }
    }
}
