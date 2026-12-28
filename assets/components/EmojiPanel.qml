import bb.cascades 1.4
import bb.system 1.2
import "EmojiData.js" as EmojiData

// Takes the keyboard's place below the input bar: server tabs on top, then a grid. The
// ListViews only build the visible cells, so only those ask for images.
Container {
    id: panel

    signal emojiPicked(string text)
    // Server whose emoji are on show; "" = the built-in ones.
    property string guildId: ""

    function refresh() {
        chatController.prepareEmojiPanel();
        var model = chatController.emojiTabsModel;
        panel.guildId = "";
        for (var i = 0; i < model.size(); ++ i) {
            var tab = model.data([ i ]);
            if (tab.selected) {
                panel.guildId = tab.guildId;
            }
        }
    }

    attachedObjects: [
        SystemToast {
            id: lockedToast
            body: qsTr("Discord needs Nitro to use this emoji here.")
        }
    ]

    onCreationCompleted: {
        systemModel.append(EmojiData.all(true));
    }

    horizontalAlignment: HorizontalAlignment.Fill
    preferredHeight: ui.du(34)
    background: Color.create("#1E1F22")
    layout: StackLayout {}

    ListView {
        id: tabList
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: ui.du(8)
        maxHeight: ui.du(8)
        minHeight: ui.du(8)
        dataModel: chatController.emojiTabsModel
        layout: StackListLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        function itemType(data, indexPath) {
            return "";
        }
        onTriggered: {
            var tab = dataModel.data(indexPath);
            panel.guildId = tab.guildId;
            chatController.selectEmojiGuild(tab.guildId);
        }
        listItemComponents: [
            ListItemComponent {
                type: ""
                Container {
                    preferredWidth: ui.du(8)
                    minWidth: ui.du(8)
                    preferredHeight: ui.du(8)
                    background: ListItemData.selected ? Color.create("#404249") : Color.Transparent
                    layout: DockLayout {}
                    Label {
                        visible: ListItemData.icon === ""
                        text: ListItemData.label
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Center
                        textStyle.color: Color.White
                    }
                    ImageView {
                        visible: ListItemData.icon !== ""
                        imageSource: ListItemData.icon
                        preferredWidth: ui.du(6)
                        preferredHeight: ui.du(6)
                        scalingMethod: ScalingMethod.AspectFit
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Center
                    }
                }
            }
        ]
    }

    ListView {
        visible: panel.guildId === ""
        horizontalAlignment: HorizontalAlignment.Fill
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
        dataModel: ArrayDataModel {
            id: systemModel
        }
        layout: GridListLayout {
            columnCount: 8
            cellAspectRatio: 1.0
            headerMode: ListHeaderMode.None
        }
        function itemType(data, indexPath) {
            return "";
        }
        onTriggered: {
            panel.emojiPicked(systemModel.data(indexPath).ch);
        }
        listItemComponents: [
            ListItemComponent {
                type: ""
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    layout: DockLayout {}
                    ImageView {
                        imageSource: ListItemData.image
                        preferredWidth: ui.du(6)
                        preferredHeight: ui.du(6)
                        scalingMethod: ScalingMethod.AspectFit
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Center
                    }
                }
            }
        ]
    }

    ListView {
        id: serverList
        visible: panel.guildId !== ""
        horizontalAlignment: HorizontalAlignment.Fill
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
        dataModel: chatController.emojiGridModel
        layout: GridListLayout {
            columnCount: 8
            cellAspectRatio: 1.0
            headerMode: ListHeaderMode.None
        }
        function itemType(data, indexPath) {
            return "";
        }
        // Bridge for the delegate, which cannot see chatController.
        function loadImage(url) {
            chatController.loadEmojiImage(url);
        }
        onTriggered: {
            var emoji = dataModel.data(indexPath);
            if (emoji.locked) {
                lockedToast.show();
                return;
            }
            panel.emojiPicked(chatController.useCustomEmoji(emoji.id, emoji.name, emoji.animated) + " ");
        }
        listItemComponents: [
            ListItemComponent {
                type: ""
                Container {
                    id: cell
                    // Changes when a recycled cell gets another emoji that is not cached yet.
                    property string wantedUrl: ListItemData.image === "" ? ListItemData.url : ""
                    onWantedUrlChanged: {
                        if (wantedUrl !== "" && cell.ListItem.view) {
                            cell.ListItem.view.loadImage(wantedUrl);
                        }
                    }
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    layout: DockLayout {}
                    ImageView {
                        imageSource: ListItemData.image
                        opacity: ListItemData.locked ? 0.35 : 1.0
                        preferredWidth: ui.du(6)
                        preferredHeight: ui.du(6)
                        scalingMethod: ScalingMethod.AspectFit
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Center
                    }
                }
            }
        ]
    }
}
