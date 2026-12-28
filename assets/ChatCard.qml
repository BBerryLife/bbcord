import bb.cascades 1.4
import bb.cascades.pickers 1.0
import bb.system 1.2
import QtQuick 1.0
import "media"
import "components"

Page {
    id: chatPage

    property string channelName: "general"

    property string replyMessageId: ""
    property string replyAuthor: ""
    property string replyMessage: ""
    // Id of the message to flash after a scrollToMessage() jump (reply-quote tap);
    // read by each MessageBubble delegate via jumpHighlighted (ListView has no
    // item-at-index API).
    property string highlightedMessageId: ""
    property string editingMessageId: ""
    property bool active: true
    property bool olderLoadRequested: false
    property bool olderScrollReady: false
    property bool compactMessageEnabled: false
    property bool hasComposedText: false
    // Header bell state. UI only for now: nothing is sent to Discord yet.
    property bool channelNotificationsOn: true
    // False for DMs and for threads themselves: neither can hold threads.
    property bool threadsAvailable: false
    // False for DMs: the member list only exists for server channels.
    property bool membersAvailable: false
    property bool newerScrollReady: false
    // True once the user has scrolled 10 or more messages up: new messages then leave the
    // view alone and "Jump to latest" shows, until the list is back at the end.
    property bool readingOlder: false
    property int lastFirstVisible: -1
    property variant searchPanelRef: null
    property variant emojiPanelRef: null
    property bool emojiPanelOpen: false
    property variant channelMenuRef: null
    property variant pinsPanelRef: null
    // Side of the square header buttons; follows the real title bar height.
    property int headerButtonSize: ui.du(10.0)
    // Icons are a little smaller than the header.
    property int headerIconSize: Math.round(headerButtonSize * 0.85)
    // True once the page has left the navigation stack (see handlePopped()).
    property bool closeHandled: false

    // Kept for programmatic close; the header has no back button, the page is closed by
    // swiping it away (NavigationPane peek/pop).
    signal backRequested
    // Emitted once when the page leaves the stack, by swipe or by backRequested -> pop().
    signal closed
    signal memberListRequested
    signal threadsRequested
    signal channelMentionRequested(string channelId, string channelName, bool isForum)

    // Threads is no longer an action-bar entry; ServerList.qml opens ThreadList.qml
    // directly for Forum/Media channels.
    actionBarVisibility: ChromeVisibility.Hidden

    // Native TitleBar in free-form mode: the channel header lives in it. Left: "#" + channel
    // name. Right: threads, notifications, pin, menu. A free-form title bar has
    // no back button: swipe the page away to close it.
    titleBar: TitleBar {
        id: titleBar
        kind: TitleBarKind.FreeForm
        scrollBehavior: TitleBarScrollBehavior.Sticky

        kindProperties: FreeFormTitleBarKindProperties {
            Container {
                id: channelHeader
                horizontalAlignment: HorizontalAlignment.Fill
                // No own background: the theme's title bar colour shows, like other headers.
                verticalAlignment: VerticalAlignment.Fill
                leftPadding: ui.du(1.5)
                rightPadding: ui.du(0.5)

                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                attachedObjects: [
                    LayoutUpdateHandler {
                        onLayoutFrameChanged: {
                            if (layoutFrame.height > 0) {
                                chatPage.headerButtonSize = layoutFrame.height;
                            }
                        }
                    }
                ]

                Container {
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1.0
                    }
                    verticalAlignment: VerticalAlignment.Center

                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    ImageView {
                        verticalAlignment: VerticalAlignment.Center
                        imageSource: "asset:///images/icons/hash.png"
                        preferredWidth: ui.du(5.0)
                        preferredHeight: ui.du(5.0)
                        minWidth: ui.du(5.0)
                        minHeight: ui.du(5.0)
                        rightMargin: ui.du(0.5)
                    }

                    Label {
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1.0
                        }
                        verticalAlignment: VerticalAlignment.Center
                        text: chatPage.channelName
                        multiline: false
                        textStyle.fontSize: FontSize.Medium
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.color: Color.create("#F2F3F5")
                    }
                }

                ImageButton {
                    id: threadsButton
                    navigation.focusPolicy: applicationUI.squareScreen ? NavigationFocusPolicy.NotFocusable : NavigationFocusPolicy.Default
                    visible: chatPage.threadsAvailable
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: chatPage.headerIconSize
                    preferredHeight: chatPage.headerIconSize
                    defaultImageSource: "asset:///images/icons/ic_channel_thread.png"
                    pressedImageSource: "asset:///images/icons/ic_channel_thread.png"
                    disabledImageSource: "asset:///images/icons/ic_channel_thread.png"

                    onClicked: {
                        chatPage.threadsRequested();
                    }
                }

                ImageButton {
                    id: notificationsButton
                    navigation.focusPolicy: applicationUI.squareScreen ? NavigationFocusPolicy.NotFocusable : NavigationFocusPolicy.Default
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: chatPage.headerIconSize
                    preferredHeight: chatPage.headerIconSize
                    defaultImageSource: chatPage.channelNotificationsOn ? "asset:///images/icons/ic_notifications_on.png" : "asset:///images/icons/ic_notifications_off.png"
                    pressedImageSource: chatPage.channelNotificationsOn ? "asset:///images/icons/ic_notifications_on.png" : "asset:///images/icons/ic_notifications_off.png"
                    disabledImageSource: chatPage.channelNotificationsOn ? "asset:///images/icons/ic_notifications_on.png" : "asset:///images/icons/ic_notifications_off.png"

                    onClicked: {
                        chatPage.channelNotificationsOn = ! chatPage.channelNotificationsOn;
                        chatController.setChannelNotificationsEnabled(chatController.currentChannelId, chatPage.channelNotificationsOn);
                    }
                }

                ImageButton {
                    id: pinButton
                    navigation.focusPolicy: applicationUI.squareScreen ? NavigationFocusPolicy.NotFocusable : NavigationFocusPolicy.Default
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: chatPage.headerIconSize
                    preferredHeight: chatPage.headerIconSize
                    defaultImageSource: "asset:///images/icons/ic_pin.png"
                    pressedImageSource: "asset:///images/icons/ic_pin.png"
                    disabledImageSource: "asset:///images/icons/ic_pin.png"

                    onClicked: {
                        chatPage.openPins();
                    }
                }

                ImageButton {
                    id: menuButton
                    navigation.focusPolicy: applicationUI.squareScreen ? NavigationFocusPolicy.NotFocusable : NavigationFocusPolicy.Default
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: chatPage.headerIconSize
                    preferredHeight: chatPage.headerIconSize
                    defaultImageSource: "asset:///images/icons/ic_menu.png"
                    pressedImageSource: "asset:///images/icons/ic_menu.png"
                    disabledImageSource: "asset:///images/icons/ic_menu.png"

                    onClicked: {
                        chatPage.openChannelMenu();
                    }
                }

            }
        }
    }

    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill

        layout: StackLayout {}

        Container {
            id: chatArea

            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1.0
            }

            layout: DockLayout {}

            // Physical keyboard: any touch on the message area takes the focus out of the input
            // bar and parks it on the hidden sink. Raw touch: a TapHandler misses the background.
            onTouch: {
                if (applicationUI.squareScreen && event.isDown()) {
                    inputMessage.loseFocus();
                    focusSink.requestFocus();
                }
            }

            ListView {
                id: messageList
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                dataModel: chatController.chatDataModel
                // Off in history view, or appended pages would drag the list past them.
                stickToEdgePolicy: (chatController.viewingHistory || chatPage.readingOlder) ? ListViewStickToEdgePolicy.Default : ListViewStickToEdgePolicy.End
                scrollRole: ScrollRole.Main
                property bool compactMessageEnabled: chatPage.compactMessageEnabled
                // Mirrors compactMessageEnabled: delegates run in their own component scope and
                // cannot resolve "chatPage", but can reach this ListView via ListItem.view.
                property string highlightedMessageId: chatPage.highlightedMessageId

                listItemComponents: [
                    // Member-join system line ("-> name hopped into the server."): Discord
                    // sends these as type 7 with empty content, which rendered as a blank
                    // bubble with only an avatar. No avatar, no "Wave to say hi" button.
                    ListItemComponent {
                        type: "join"

                        Container {
                            id: joinRow
                            horizontalAlignment: HorizontalAlignment.Fill
                            leftPadding: ui.du(2.0)
                            rightPadding: ui.du(2.0)
                            topPadding: ui.du(1.2)
                            bottomPadding: ui.du(0.8)

                            layout: StackLayout {
                                orientation: LayoutOrientation.LeftToRight
                            }

                            // Same 13 phrases as the official client; %1 is the member name.
                            // The phrase is chosen by ListItemData.joinVariant (message time
                            // modulo 13, like Discord) so a message always reads the same.
                            function escapeHtml(text) {
                                return String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
                            }

                            function joinHtml(name, variant) {
                                var phrases = [
                                    "%1 joined the party.",
                                    "%1 is here.",
                                    "Welcome, %1. We hope you've brought pizza.",
                                    "A wild %1 appeared.",
                                    "%1 just landed.",
                                    "%1 just slid into the server.",
                                    "%1 just showed up!",
                                    "Welcome %1. Say hi!",
                                    "%1 hopped into the server.",
                                    "Everyone welcome %1!",
                                    "Glad you're here, %1.",
                                    "Good to see you, %1.",
                                    "Yay you made it, %1!"
                                ];
                                var index = (variant >= 0 && variant < phrases.length) ? variant : 0;
                                var boldName = "<b><font color=\"#F2F3F5\">" + escapeHtml(name) + "</font></b>";
                                return phrases[index].split("%1").map(function(part) {
                                    return escapeHtml(part);
                                }).join(boldName);
                            }

                            Label {
                                text: "\u2192"
                                verticalAlignment: VerticalAlignment.Top
                                rightMargin: ui.du(1.0)
                                textStyle.fontSize: FontSize.Small
                                textStyle.color: Color.create("#23A55A")
                            }

                            Label {
                                layoutProperties: StackLayoutProperties {
                                    spaceQuota: 1.0
                                }
                                multiline: true
                                textFormat: TextFormat.Html
                                text: joinRow.joinHtml(ListItemData.author, ListItemData.joinVariant)
                                textStyle.fontSize: FontSize.XSmall
                                textStyle.color: Color.create("#949BA4")
                            }

                            Label {
                                text: ListItemData.time
                                verticalAlignment: VerticalAlignment.Top
                                leftMargin: ui.du(0.8)
                                opacity: 0.5
                                textStyle.fontSize: FontSize.XXSmall
                                textStyle.color: Color.create("#C9CDD3")
                            }
                        }
                    },

                    ListItemComponent {
                        type: ""

                        MessageBubble {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredWidth: ListItem.view.width
                            messageId: ListItemData.id
                            authorId: ListItemData.authorId
                            author: ListItemData.author
                            authorColor: ListItemData.authorColor !== undefined && ListItemData.authorColor !== "" ? ListItemData.authorColor : "#F2F3F5"
                            initials: ListItemData.initials
                            avatarSource: ListItemData.avatarSource
                            avatarColor: ListItemData.avatarColor
                            time: ListItemData.time
                            timestampMs: ListItemData.timestampMs
                            message: ListItemData.message
                            messageHtml: ListItemData.messageHtml
                            emojiSegments: ListItemData.emojiSegments
                            emojiOnly: ListItemData.emojiOnly === true
                            replyAuthor: ListItemData.replyAuthor
                            replyMessage: ListItemData.replyMessage
                            replyMessageHtml: ListItemData.replyMessageHtml
                            replyMessageId: ListItemData.replyMessageId
                            mentionsCurrentUser: ListItemData.mentionsCurrentUser === true
                            image: ListItemData.image
                            imageLoading: ListItemData.imageLoading
                            imageLoadFailed: ListItemData.imageLoadFailed
                            imageWidth: ListItemData.imageWidth
                            imageHeight: ListItemData.imageHeight
                            attachmentUrl: ListItemData.attachmentUrl
                            attachmentName: ListItemData.attachmentName
                            attachmentIsImage: ListItemData.attachmentIsImage
                            attachments: ListItemData.attachments
                            isGroupStart: ListItemData.isGroupStart
                            isGroupEnd: ListItemData.isGroupEnd
                            showAvatar: ListItemData.showAvatar
                            showUsername: ListItemData.showUsername
                            showTimestamp: ListItemData.showTimestamp
                            compactMessage: ListItem.view.compactMessageEnabled
                            pending: ListItemData.pending
                            failed: ListItemData.failed
                            edited: ListItemData.edited
                            ownMessage: ListItemData.ownMessage === true
                            deleteAllowed: ListItemData.deleteAllowed === true
                            channelMentions: ListItemData.channelMentions

                            // A binding, not a signal handler: the target delegate often does not
                            // exist yet when the jump starts (the list is virtualized and scrolls
                            // with an animation), so a one-shot onHighlightedMessageIdChanged missed
                            // it. A binding is evaluated when the delegate is created or recycled
                            // too. "chatPage" is not resolvable from delegate scope; highlightedMessageId
                            // is the alias on the ListView, cleared by chatPage's jumpHighlightTimer.
                            jumpHighlighted: ListItem.view.highlightedMessageId !== "" && ListItem.view.highlightedMessageId === ListItemData.id

                            onEditRequested: {
                                ListItem.view.startEdit(messageId, message);
                            }

                            onDeleteRequested: {
                                ListItem.view.deleteMessage(messageId);
                            }

                            onReplyRequested: {
                                ListItem.view.setReply(messageId, author, message);
                            }

                            onReplyPreviewTapped: {
                                ListItem.view.scrollToMessage(messageId);
                            }

                            onCopyRequested: {
                                ListItem.view.copyMessage(text);
                            }

                            onChannelMentionRequested: {
                                ListItem.view.openChannelMention(channelId, channelName, isForum);
                            }

                            onAttachmentOpenRequested: {
                                ListItem.view.openAttachment(url);
                            }

                            onImagePreviewRequested: {
                                ListItem.view.previewImage(url, imageWidth, imageHeight);
                            }

                            onAttachmentImageLoadRequested: {
                                ListItem.view.loadAttachmentImage(url);
                            }
                        }
                    }
                ]

                function itemType(data, indexPath) {
                    return data.messageType === 7 ? "join" : "";
                }

                function startEdit(messageId, message) {
                    chatPage.startEdit(messageId, message);
                }

                function setReply(messageId, author, message) {
                    chatPage.setReply(messageId, author, message);
                }

                function scrollToMessage(messageId) {
                    chatPage.scrollToMessage(messageId);
                }

                function loadAttachmentImage(url) {
                    chatController.requestCachedImage(url);
                }

                function deleteMessage(messageId) {
                    chatController.deleteMessage(messageId);
                }

                function copyMessage(text) {
                    chatController.copyText(text);
                }

                function openChannelMention(channelId, channelName, isForum) {
                    chatPage.channelMentionRequested(channelId, channelName, isForum);
                }

                function openAttachment(url) {
                    chatController.openAttachment(url);
                }

                function previewImage(url, imageWidth, imageHeight) {
                    chatPage.openImagePreview(url, imageWidth, imageHeight);
                }

                onDataModelChanged: {
                    chatPage.scrollToBottom();
                }

                attachedObjects: [
                    ListScrollStateHandler {
                        onAtBeginningChanged: {
                            if (!atBeginning) {
                                chatPage.olderScrollReady = true;
                            } else if (chatPage.olderScrollReady) {
                                chatPage.requestOlderFromScroll();
                            }
                        }
                        onFirstVisibleItemChanged: {
                            chatPage.trackScroll(firstVisibleItem);
                        }
                        onAtEndChanged: {
                            if (atEnd) {
                                chatPage.readingOlder = false;
                            }
                            if (!atEnd) {
                                chatPage.newerScrollReady = true;
                            } else if (chatPage.newerScrollReady && chatController.viewingHistory) {
                                chatPage.newerScrollReady = false;
                                chatController.requestNewerMessages();
                            }
                        }
                    }
                ]
            }

            FocusSink {
                id: focusSink
                horizontalAlignment: HorizontalAlignment.Left
                verticalAlignment: VerticalAlignment.Top
            }

            Container {
                visible: chatController.viewingHistory || chatPage.readingOlder
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Bottom
                bottomPadding: ui.du(1.0)

                Button {
                    text: qsTr("Jump to latest")
                    preferredWidth: ui.du(32)
                    color: Color.create("#5865F2")
                    onClicked: {
                        if (chatController.viewingHistory) {
                            chatController.returnToLatest();
                        }
                        chatPage.jumpToEnd();
                    }
                }
            }

            Container {
                visible: appStore.chatLoadingBefore
                preferredHeight: ui.du(6.0)
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Top
                background: Color.create("#8518191c")
                
                Container {
                    preferredHeight: ui.du(6.0)
                    verticalAlignment: VerticalAlignment.Center
                    horizontalAlignment: HorizontalAlignment.Center
                    
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    ActivityIndicator {
                        running: appStore.chatLoadingBefore
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Center
                    }
                    
                    Label {
                        text: qsTr("Loading more messages...")
                        textStyle.fontSize: FontSize.XSmall
                        opacity: 0.6
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Center
                    }
                }

                
            }
        }

        // Reserved strip between the chat and the input bar. It keeps its height even when
        // nobody is typing, so the chat does not jump when the text appears. Black, so it reads
        // as a gap of its own instead of making the input bar look taller.
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            background: Color.Black
            preferredHeight: ui.du(3.5)
            minHeight: ui.du(3.5)
            maxHeight: ui.du(3.5)
            leftPadding: ui.du(1.5)
            rightPadding: ui.du(1.5)

            layout: DockLayout {
            }

            Label {
                text: chatController.typingText
                visible: chatController.typingText !== ""
                multiline: false
                textStyle.fontSize: FontSize.XSmall
                textStyle.color: Color.create("#B5BAC1")
                horizontalAlignment: HorizontalAlignment.Left
                verticalAlignment: VerticalAlignment.Center
            }
        }

        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            background: Color.create("#18191C")

            layout: StackLayout {
            }

            topPadding: ui.du(1.5)
            bottomPadding: ui.du(1.5)
            leftPadding: ui.du(1.5)
            rightPadding: ui.du(1.5)

            Container {
                visible: chatPage.replyAuthor !== ""
                horizontalAlignment: HorizontalAlignment.Fill
                bottomMargin: ui.du(1.0)

                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                ImageButton {
                    preferredWidth: ui.du(3.0)
                    preferredHeight: ui.du(3.0)
                    verticalAlignment: VerticalAlignment.Center
                    defaultImageSource: "asset:///images/icons/x.png"

                    onClicked: {
                        chatPage.clearReply();
                    }
                    pressedImageSource: "asset:///images/icons/x-hold.png"
                    disabledImageSource: "asset:///images/icons/x-disabled.png"
                    maxWidth: ui.du(3.0)
                    maxHeight: ui.du(3.0)
                    minWidth: ui.du(3.0)
                    minHeight: ui.du(3.0)
                }

                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Center

                    Label {
                        text: qsTr("Replying to ") + chatPage.replyAuthor
                        textStyle.fontSize: FontSize.XXSmall
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.color: Color.create("#F2F3F5")
                    }

                    Label {
                        text: chatPage.replyMessage
                        topMargin: ui.du(-0.3)
                        textStyle.fontSize: FontSize.XXSmall
                        textStyle.color: Color.create("#B5BAC1")
                    }
                }
            }

            Container {
                visible: chatController.hasPendingAttachment
                horizontalAlignment: HorizontalAlignment.Fill
                bottomMargin: ui.du(1.0)

                layout: StackLayout {
                }

                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    bottomMargin: ui.du(0.8)

                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    Label {
                        text: qsTr("Attachments")
                        horizontalAlignment: HorizontalAlignment.Fill
                        textStyle.fontSize: FontSize.XXSmall
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.color: Color.create("#F2F3F5")
                        rightMargin: ui.du(0.0)
                    }

                    ImageButton {
                        preferredWidth: ui.du(3.0)
                        preferredHeight: ui.du(3.0)
                        defaultImageSource: "asset:///images/icons/x.png"
                        pressedImageSource: "asset:///images/icons/x-hold.png"
                        disabledImageSource: "asset:///images/icons/x-disabled.png"

                        onClicked: {
                            chatController.clearPendingAttachment();
                        }
                        leftMargin: ui.du(0.5)
                    }
                }

                ListView {
                    id: pendingAttachmentList
                    horizontalAlignment: HorizontalAlignment.Fill
                    preferredHeight: ui.du(15.0)
                    dataModel: chatController.pendingAttachmentsModel

                    layout: StackListLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }

                    listItemComponents: [
                        ListItemComponent {
                            type: ""

                            Container {
                                id: pendingAttachmentItem
                                preferredWidth: ui.du(18.0)
                                preferredHeight: ui.du(14.0)
                                rightMargin: ui.du(1.0)
                                background: Color.create("#2B2D31")

                                layout: DockLayout {
                                }

                                Container {
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    verticalAlignment: VerticalAlignment.Fill
                                    topPadding: ui.du(1.0)
                                    bottomPadding: ui.du(1.0)
                                    leftPadding: ui.du(1.0)
                                    rightPadding: ui.du(1.0)

                                    layout: StackLayout {
                                    }

                                    ImageView {
                                        visible: ListItemData.isImage
                                        imageSource: ListItemData.preview
                                        horizontalAlignment: HorizontalAlignment.Fill
                                        preferredHeight: ui.du(8.0)
                                        scalingMethod: ScalingMethod.AspectFit
                                    }

                                    Label {
                                        visible: ! ListItemData.isImage
                                        text: qsTr("File")
                                        horizontalAlignment: HorizontalAlignment.Center
                                        preferredHeight: ui.du(8.0)
                                        verticalAlignment: VerticalAlignment.Center
                                        textStyle.fontSize: FontSize.Small
                                        textStyle.color: Color.create("#F2F3F5")
                                    }

                                    Label {
                                        text: ListItemData.name
                                        multiline: false
                                        topMargin: ui.du(0.5)
                                        textStyle.fontSize: FontSize.XXSmall
                                        textStyle.color: Color.create("#B5BAC1")
                                    }
                                }

                                ImageButton {
                                    horizontalAlignment: HorizontalAlignment.Right
                                    verticalAlignment: VerticalAlignment.Top
                                    preferredWidth: ui.du(5.0)
                                    preferredHeight: ui.du(5.0)
                                    defaultImageSource: "asset:///images/icons/x.png"
                                    pressedImageSource: "asset:///images/icons/x-hold.png"
                                    disabledImageSource: "asset:///images/icons/x-disabled.png"

                                    onClicked: {
                                        pendingAttachmentItem.ListItem.view.removePendingAttachment(pendingAttachmentItem.ListItem.indexPath[0]);
                                    }
                                }
                            }
                        }
                    ]

                    function itemType(data, indexPath) {
                        return "";
                    }

                    function removePendingAttachment(index) {
                        chatController.removePendingAttachment(index);
                    }
                }
            }

            Label {
                visible: chatController.pendingAttachmentError !== ""
                text: chatController.pendingAttachmentError
                bottomMargin: ui.du(1.0)
                textStyle.fontSize: FontSize.XXSmall
                textStyle.color: Color.create("#ED4245")
            }

            Container {
                horizontalAlignment: HorizontalAlignment.Fill

                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                ImageButton {
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.du(7.0)
                    preferredHeight: ui.du(7.0)

                    onClicked: {
                        attachmentPicker.open();
                    }
                    defaultImageSource: "asset:///images/icons/paperclip.png"
                    pressedImageSource: "asset:///images/icons/paperclip-hold.png"
                    disabledImageSource: "asset:///images/icons/paperclip-disabled.png"
                }

                TextArea {
                    id: inputMessage

                    hintText: qsTr("Message ") + chatPage.channelName
                    inputMode: TextAreaInputMode.Text
                    textFormat: TextFormat.Plain

                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Center

                    // Typing again brings the keyboard back in place of the panel.
                    onFocusedChanged: {
                        if (focused && chatPage.emojiPanelOpen) {
                            chatPage.setEmojiPanel(false);
                        }
                    }

                    input {
                        submitKey: SubmitKey.Send

                        onSubmitted: {
                            chatPage.sendCurrentMessage();
                        }
                    }

                    // The sendButton.enabled binding is not always re-evaluated on keystrokes, so it
                    // is updated explicitly via a signal.
                    onTextChanging: {
                        chatPage.hasComposedText = text.length > 0;
                        // Typing indicator, like the official client (not while
                        // editing an existing message). Throttled in C++.
                        if (text.length > 0 && chatPage.editingMessageId === "") {
                            chatController.notifyTyping();
                        }
                    }
                }

                // Emoticon button, left of Send: swaps the keyboard for the emoji panel.
                ImageButton {
                    id: emoticonButton
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.du(8.0)
                    preferredHeight: ui.du(8.0)

                    defaultImageSource: chatPage.emojiPanelOpen ? "asset:///images/icons/ic_keyboard_enabled.png" : "asset:///images/icons/ic_emoticon_enabled_white.png"
                    pressedImageSource: chatPage.emojiPanelOpen ? "asset:///images/icons/ic_keyboard_enabled.png" : "asset:///images/icons/ic_emoticon_enabled_white.png"
                    disabledImageSource: chatPage.emojiPanelOpen ? "asset:///images/icons/ic_keyboard_enabled.png" : "asset:///images/icons/ic_emoticon_enabled_white.png"

                    onClicked: {
                        chatPage.setEmojiPanel(! chatPage.emojiPanelOpen);
                    }
                }

                ImageButton {
                    id: sendButton
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.du(7.0)
                    preferredHeight: ui.du(7.0)

                    enabled: chatPage.hasComposedText || chatController.hasPendingAttachment
                    opacity: enabled ? 1.0 : 0.4

                    defaultImageSource: "asset:///images/icons/send.png"
                    pressedImageSource: "asset:///images/icons/send.png"
                    disabledImageSource: "asset:///images/icons/send.png"

                    onClicked: {
                        chatPage.sendCurrentMessage();
                    }
                }
            }

            Container {
                visible: chatPage.editingMessageId !== ""
                horizontalAlignment: HorizontalAlignment.Fill
                topMargin: ui.du(0.8)

                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }

                Label {
                    text: qsTr("Editing message")
                    horizontalAlignment: HorizontalAlignment.Fill
                    textStyle.fontSize: FontSize.XXSmall
                    textStyle.color: Color.create("#B5BAC1")
                    verticalAlignment: VerticalAlignment.Center
                }

                ImageButton {
                    preferredWidth: ui.du(3.0)
                    preferredHeight: ui.du(3.0)
                    defaultImageSource: "asset:///images/icons/x.png"
                    pressedImageSource: "asset:///images/icons/x-hold.png"
                    disabledImageSource: "asset:///images/icons/x-disabled.png"

                    onClicked: {
                        chatPage.cancelEdit();
                    }
                    verticalAlignment: VerticalAlignment.Center
                }
            }

            // The emoji panel is added here, below the input bar, which it pushes up.
            Container {
                id: emojiSlot
                visible: chatPage.emojiPanelOpen
                horizontalAlignment: HorizontalAlignment.Fill
                topMargin: ui.du(1.0)
            }
        }
    }

    attachedObjects: [
        // The list needs a moment to lay out a freshly loaded window before scrolling.
        Timer {
            id: jumpScrollTimer
            property string messageId
            interval: 250
            onTriggered: {
                chatPage.scrollToMessage(messageId);
            }
        },
        SystemDialog {
            id: emptyDmWarningDialog
            title: qsTr("First message in this DM")
            body: qsTr("Discord's spam filter often flags a first DM sent from a third-party client, and the account can be restricted or banned. To be safe, send the first message from the official Discord app, then reply here. Send anyway?")
            confirmButton.label: qsTr("Send anyway")
            cancelButton.label: qsTr("Cancel")

            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection) {
                    var text = inputMessage.text.replace(/^\s+|\s+$/g, "");
                    if (text.length > 0 || chatController.hasPendingAttachment) {
                        chatPage.performSend(text);
                    }
                }
            }
        },
        // Long enough to cover the scroll animation plus a moment to spot the message.
        Timer {
            id: jumpHighlightTimer
            interval: 3000
            repeat: false
            onTriggered: {
                chatPage.highlightedMessageId = "";
            }
        },
        FilePicker {
            id: attachmentPicker
            title: qsTr("Attach files")
            mode: FilePickerMode.PickerMultiple
            type: FileType.Other
            viewMode: FilePickerViewMode.Default

            onFileSelected: {
                chatController.addPendingAttachments(selectedFiles);
            }
        },
        ImagePreview {
            id: imagePreviewSheet
        },
        // Built on first use. The dialogs report back through signals.
        ComponentDefinition {
            id: channelMenuDefinition
            ChannelMenu {
            }
        },
        ComponentDefinition {
            id: emojiPanelDefinition
            source: "asset:///components/EmojiPanel.qml"
        },
        ComponentDefinition {
            id: pinsPanelDefinition
            PinnedPanel {
            }
        }
    ]

    function openChannelMenu() {
        var menu = channelMenuRef;
        if (!menu) {
            menu = channelMenuDefinition.createObject();
            menu.membersPicked.connect(function () {
                chatPage.memberListRequested();
            });
            menu.searchPicked.connect(function () {
                chatPage.openSearch();
            });
            channelMenuRef = menu;
        }
        // Same gap under the header as to the right screen edge (the extra clears the
        // title bar's accent line).
        menu.topInset = chatPage.headerButtonSize + ui.du(1.5);
        menu.showMembers = chatPage.membersAvailable;
        menu.open();
    }

    function openPins() {
        var panel = pinsPanelRef;
        if (!panel) {
            panel = pinsPanelDefinition.createObject();
            panel.jumpRequested.connect(function (messageId) {
                pinsPanelRef.close();
                chatController.jumpToMessage(messageId);
            });
            panel.imageRequested.connect(function (url, imageWidth, imageHeight) {
                pinsPanelRef.close();
                chatPage.openImagePreview(url, imageWidth, imageHeight);
            });
            panel.channelRequested.connect(function (channelId, channelName, isForum) {
                pinsPanelRef.close();
                chatPage.channelMentionRequested(channelId, channelName, isForum);
            });
            pinsPanelRef = panel;
        }
        panel.topInset = chatPage.headerButtonSize + ui.du(3.0);
        chatController.requestPins();
        panel.open();
    }

    function setEmojiPanel(open) {
        if (open) {
            var panel = emojiPanelRef;
            if (!panel) {
                panel = emojiPanelDefinition.createObject();
                panel.emojiPicked.connect(function (text) {
                    inputMessage.editor.insertPlainText(text);
                    chatPage.hasComposedText = inputMessage.text.length > 0;
                });
                emojiSlot.add(panel);
                emojiPanelRef = panel;
            }
            panel.refresh();
            inputMessage.loseFocus();
        }
        chatPage.emojiPanelOpen = open;
    }

    function openSearch() {
        var panel = searchPanelRef;
        if (!panel) {
            panel = pinsPanelDefinition.createObject();
            panel.searchMode = true;
            panel.jumpRequested.connect(function (messageId) {
                searchPanelRef.close();
                chatController.jumpToMessage(messageId);
            });
            panel.imageRequested.connect(function (url, imageWidth, imageHeight) {
                searchPanelRef.close();
                chatPage.openImagePreview(url, imageWidth, imageHeight);
            });
            panel.channelRequested.connect(function (channelId, channelName, isForum) {
                searchPanelRef.close();
                chatPage.channelMentionRequested(channelId, channelName, isForum);
            });
            searchPanelRef = panel;
        }
        panel.topInset = chatPage.headerButtonSize + ui.du(3.0);
        panel.open();
        panel.focusSearch();
    }

    function setReply(messageId, author, message) {
        replyMessageId = messageId;
        replyAuthor = author;
        replyMessage = message;
        cancelEdit();
        inputMessage.requestFocus();
    }

    function clearReply() {
        replyMessageId = "";
        replyAuthor = "";
        replyMessage = "";
    }

    function startEdit(messageId, message) {
        editingMessageId = messageId;
        inputMessage.text = message;
        chatPage.hasComposedText = inputMessage.text.length > 0;
        clearReply();
        inputMessage.requestFocus();
    }

    function cancelEdit() {
        editingMessageId = "";
    }

    function sendCurrentMessage() {
        var text = inputMessage.text.replace(/^\s+|\s+$/g, "");

        if (text.length == 0 && !chatController.hasPendingAttachment) {
            return;
        }

        // First message in a DM with no history: ask first (not while editing).
        if (editingMessageId === "" && chatController.needsEmptyDmWarning()) {
            emptyDmWarningDialog.show();
            return;
        }

        performSend(text);
    }

    function performSend(text) {
        if (editingMessageId !== "") {
            if (chatController.hasPendingAttachment) {
                chatController.clearPendingAttachment();
            }
            chatController.editMessage(editingMessageId, text);
            cancelEdit();
        } else {
            chatController.sendMessage(text, replyMessageId, replyAuthor, replyMessage);
            clearReply();
        }

        inputMessage.text = "";
        chatPage.hasComposedText = false;
        // Your own message is always brought into view.
        if (readingOlder) {
            jumpToEnd();
        }
    }

    function requestOlderFromScroll() {
        if (!active) {
            return;
        }

        if (olderLoadRequested || chatController.isLoadingBefore() || !chatController.hasMoreBefore()) {
            return;
        }

        olderLoadRequested = true;
        chatController.requestOlderMessages();
    }

    function trackScroll(indexPath) {
        if (!indexPath || indexPath.length === 0) {
            return;
        }
        var first = indexPath[0];
        var last = lastFirstVisible;
        lastFirstVisible = first;
        // Only a gradual move upwards is the user scrolling; a rebuilt list jumps.
        if (first < last && last - first < 10 && chatController.chatDataModel.size() - 1 - first >= 10) {
            readingOlder = true;
        }
    }

    // Without animation, so the rows passed on the way do not count as scrolling.
    function jumpToEnd() {
        readingOlder = false;
        lastFirstVisible = -1;
        messageList.scrollToPosition(ScrollPosition.End, ScrollAnimation.None);
    }

    function scrollToBottom() {
        var count = chatController.chatDataModel.size();
        if (count <= 0) {
            return;
        }

        messageList.scrollToItem([ count - 1 ], ScrollAnimation.Default);
    }

    function scrollToMessage(messageId) {
        // Jump to the original message when its reply-quote box is tapped.
        // indexForMessage() returns -1 if it is not loaded; then do nothing.
        var index = chatController.indexForMessage(messageId);
        if (index < 0) {
            return;
        }

        messageList.scrollToItem([ index ], ScrollAnimation.Default);
        // Set before the target delegate may exist; delegates bind to this id (see the
        // jumpHighlighted binding), then the timer clears it. Restart the timer so a
        // second tap on the same quote flashes again.
        highlightedMessageId = "";
        highlightedMessageId = messageId;
        jumpHighlightTimer.running = false;
        jumpHighlightTimer.running = true;
    }

    function clearForChannelSwitch() {
        replyMessageId = "";
        replyAuthor = "";
        replyMessage = "";
        editingMessageId = "";
        olderLoadRequested = false;
        olderScrollReady = false;
        // Reset on channel change: ids are per-channel, so an old id could match a
        // different message in the new channel.
        highlightedMessageId = "";
        readingOlder = false;
        lastFirstVisible = -1;
        channelNotificationsOn = chatController.channelNotificationsEnabled(chatController.currentChannelId);
    }

    function deactivatePage() {
        active = false;
    }

    // Called by main.qml's onPopTransitionEnded for every popped page. A swipe-close pops the
    // page without any QML handler of ours running, so the channel cleanup that the old back
    // button did (via backRequested) now hangs off closed(), emitted here exactly once.
    function handlePopped() {
        if (closeHandled) {
            return;
        }
        closeHandled = true;
        setEmojiPanel(false);
        disconnectSignals();
        deactivatePage();
        closed();
    }

    function openImagePreview(url, imageWidth, imageHeight) {
        imagePreviewSheet.openUrl(url, imageWidth, imageHeight);
    }

    function reactivatePage() {
        active = true;
    }

    // Named so handlePopped() can disconnect them: a popped page that stays connected
    // keeps reacting to every later message (and fails once its context is gone).
    function onChannelSwitched() {
        channelName = chatController.currentChannelName;
        clearForChannelSwitch();
    }
    function onStorePrepended(channelId, messages) {
        if (channelId == chatController.currentChannelId) {
            olderLoadRequested = false;
        }
    }
    function onStoreReset(channelId, messages) {
        if (channelId == chatController.currentChannelId) {
            olderLoadRequested = false;
            if (!readingOlder) {
                scrollToBottom();
            }
        }
    }
    function onStoreMessages(channelId, messages) {
        if (channelId == chatController.currentChannelId && !chatController.viewingHistory && !readingOlder) {
            scrollToBottom();
        }
    }
    function onHistoryChanged() {
        olderLoadRequested = false;
        newerScrollReady = false;
    }
    function onMessageJumpReady(messageId) {
        if (active) {
            jumpScrollTimer.messageId = messageId;
            jumpScrollTimer.running = false;
            jumpScrollTimer.running = true;
        }
    }

    function disconnectSignals() {
        chatController.currentChannelChanged.disconnect(chatPage.onChannelSwitched);
        chatController.historyChanged.disconnect(chatPage.onHistoryChanged);
        chatController.messageJumpReady.disconnect(chatPage.onMessageJumpReady);
        appStore.chatMessagesPrepended.disconnect(chatPage.onStorePrepended);
        appStore.chatMessagesReset.disconnect(chatPage.onStoreReset);
        appStore.chatMessagesBatched.disconnect(chatPage.onStoreMessages);
        appStore.chatMessageAdded.disconnect(chatPage.onStoreMessages);
    }

    onCreationCompleted: {
        active = true;
        channelName = chatController.currentChannelName;
        channelNotificationsOn = chatController.channelNotificationsEnabled(chatController.currentChannelId);
        chatController.currentChannelChanged.connect(chatPage.onChannelSwitched);
        chatController.historyChanged.connect(chatPage.onHistoryChanged);
        chatController.messageJumpReady.connect(chatPage.onMessageJumpReady);
        appStore.chatMessagesPrepended.connect(chatPage.onStorePrepended);
        appStore.chatMessagesReset.connect(chatPage.onStoreReset);
        appStore.chatMessagesBatched.connect(chatPage.onStoreMessages);
        appStore.chatMessageAdded.connect(chatPage.onStoreMessages);
    }
}
