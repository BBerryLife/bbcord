import bb.cascades 1.4
import ".."

// Pinned messages, or search results when searchMode is set: the same bordered box as the channel menu, but large. Each pin is a square-cornered box holding an ordinary (read-only) message.
Dialog {
    id: panel

    property int topInset: ui.du(12)
    property bool searchMode: false
    // Sized from the screen's short side: centred on square screens, and the same size
    // (anchored under the header) on tall ones. The list scrolls.
    property int boxHeight: ui.du(64)
    signal jumpRequested(string messageId)

    function focusSearch() {
        searchField.requestFocus();
    }
    signal imageRequested(string url, int imageWidth, int imageHeight)
    signal channelRequested(string channelId, string channelName, bool isForum)

    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        background: Color.create("#66000000")
        layout: DockLayout {}
        topPadding: panel.topInset
        leftPadding: ui.du(3)
        rightPadding: ui.du(3)
        attachedObjects: [
            LayoutUpdateHandler {
                onLayoutFrameChanged: {
                    var side = Math.min(layoutFrame.width, layoutFrame.height);
                    if (side > 0) {
                        panel.boxHeight = side - 2 * panel.topInset;
                    }
                }
            }
        ]
        // Only the dimmed area around the box closes the panel (the box swallows taps).
        gestureHandlers: TapHandler {
            onTapped: {
                if (event.propagationPhase == PropagationPhase.AtTarget) {
                    panel.close();
                }
            }
        }

        // Outer container = the dark grey border.
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Top
            preferredHeight: panel.boxHeight
            minHeight: panel.boxHeight
            maxHeight: panel.boxHeight
            layout: DockLayout {}
            background: Color.create("#4E5058")
            topPadding: 3
            bottomPadding: 3
            leftPadding: 3
            rightPadding: 3

            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                background: Color.create("#1E1F22")

                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    topPadding: ui.du(1.2)
                    bottomPadding: ui.du(1.2)
                    leftPadding: ui.du(1.5)
                    rightPadding: ui.du(1.5)

                    ImageView {
                        imageSource: panel.searchMode ? "asset:///images/icons/action_icon_search.png" : "asset:///images/icons/ic_pin.png"
                        preferredWidth: ui.du(6.0)
                        preferredHeight: ui.du(6.0)
                        minWidth: ui.du(6.0)
                        verticalAlignment: VerticalAlignment.Center
                    }
                    TextField {
                        id: searchField
                        visible: panel.searchMode
                        hintText: qsTr("Search this channel, then press Enter")
                        leftMargin: ui.du(1.0)
                        verticalAlignment: VerticalAlignment.Center
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1.0
                        }
                        input {
                            submitKey: SubmitKey.Search
                            onSubmitted: {
                                chatController.searchMessages(searchField.text);
                                pinList.requestFocus();
                            }
                        }
                    }
                    Label {
                        visible: ! panel.searchMode
                        text: qsTr("Pinned Messages")
                        leftMargin: ui.du(1.0)
                        verticalAlignment: VerticalAlignment.Center
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1.0
                        }
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.color: Color.White
                    }
                    // An ImageView, not an ImageButton: the button drew a focus box around
                    // the icon on keyboard devices.
                    ImageView {
                        imageSource: "asset:///images/icons/x.png"
                        preferredWidth: ui.du(6.5)
                        preferredHeight: ui.du(6.5)
                        minWidth: ui.du(6.5)
                        verticalAlignment: VerticalAlignment.Center
                        gestureHandlers: TapHandler {
                            onTapped: {
                                panel.close();
                            }
                        }
                    }
                }

                ActivityIndicator {
                    visible: panel.searchMode ? chatController.searchLoading : chatController.pinsLoading
                    running: visible
                    horizontalAlignment: HorizontalAlignment.Center
                    preferredHeight: ui.du(7)
                }

                Label {
                    visible: text !== ""
                    text: panel.searchMode ? chatController.searchStatus : chatController.pinsStatus
                    multiline: true
                    horizontalAlignment: HorizontalAlignment.Center
                    textStyle.fontSize: FontSize.Small
                    textStyle.color: Color.create("#B5BAC1")
                }

                ListView {
                    id: pinList
                    horizontalAlignment: HorizontalAlignment.Fill
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1.0
                    }
                    dataModel: panel.searchMode ? chatController.searchDataModel : chatController.pinnedDataModel
                    // MessageBubble defaults to a full-screen width, so each row is told the
                    // real one (list width minus the box's padding and border).
                    property int bubbleWidth: ui.du(60)
                    attachedObjects: [
                        LayoutUpdateHandler {
                            onLayoutFrameChanged: {
                                if (layoutFrame.width > 0) {
                                    pinList.bubbleWidth = layoutFrame.width - ui.du(2.0) - 4;
                                }
                            }
                        }
                    ]

                    function itemType(data, indexPath) {
                        return "";
                    }

                    // Bridges for the delegate, which cannot see "panel".
                    function jumpTo(messageId) {
                        panel.jumpRequested(messageId);
                    }
                    function previewImage(url, imageWidth, imageHeight) {
                        panel.imageRequested(url, imageWidth, imageHeight);
                    }
                    function openChannelMention(channelId, channelName, isForum) {
                        panel.channelRequested(channelId, channelName, isForum);
                    }
                    function openAttachment(url) {
                        chatController.openAttachment(url);
                    }
                    function loadAttachmentImage(url) {
                        chatController.requestCachedImage(url);
                    }

                    listItemComponents: [
                        ListItemComponent {
                            type: ""

                            // Square box: 2px border, then the message.
                            Container {
                                id: pinItem
                                // Set when a tap already did something inside the message
                                // (image, file, reply, channel chip), so it must not also jump.
                                property bool childHandled: false
                                horizontalAlignment: HorizontalAlignment.Fill
                                leftPadding: ui.du(1.0)
                                rightPadding: ui.du(1.0)
                                bottomPadding: ui.du(1.0)

                                Container {
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    background: Color.create("#404249")
                                    // Runs after any handler inside the message.
                                    gestureHandlers: TapHandler {
                                        onTapped: {
                                            if (pinItem.childHandled) {
                                                pinItem.childHandled = false;
                                                return;
                                            }
                                            pinItem.ListItem.view.jumpTo(ListItemData.id);
                                        }
                                    }
                                    topPadding: 2
                                    bottomPadding: 2
                                    leftPadding: 2
                                    rightPadding: 2

                                    Container {
                                        horizontalAlignment: HorizontalAlignment.Fill
                                        background: Color.create("#2B2D31")

                                        MessageBubble {
                                            readOnly: true
                                            preferredWidth: pinItem.ListItem.view.bubbleWidth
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
                                            image: ListItemData.image
                                            imageLoading: ListItemData.imageLoading
                                            imageLoadFailed: ListItemData.imageLoadFailed
                                            imageWidth: ListItemData.imageWidth
                                            imageHeight: ListItemData.imageHeight
                                            attachmentUrl: ListItemData.attachmentUrl
                                            attachmentName: ListItemData.attachmentName
                                            attachmentIsImage: ListItemData.attachmentIsImage
                                            attachments: ListItemData.attachments
                                            edited: ListItemData.edited
                                            channelMentions: ListItemData.channelMentions

                                            onReplyPreviewTapped: {
                                                pinItem.childHandled = true;
                                                pinItem.ListItem.view.jumpTo(messageId);
                                            }
                                            onChannelMentionRequested: {
                                                pinItem.childHandled = true;
                                                pinItem.ListItem.view.openChannelMention(channelId, channelName, isForum);
                                            }
                                            onAttachmentOpenRequested: {
                                                pinItem.childHandled = true;
                                                pinItem.ListItem.view.openAttachment(url);
                                            }
                                            onImagePreviewRequested: {
                                                pinItem.childHandled = true;
                                                pinItem.ListItem.view.previewImage(url, imageWidth, imageHeight);
                                            }
                                            onAttachmentImageLoadRequested: {
                                                pinItem.ListItem.view.loadAttachmentImage(url);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    ]
                }

                Button {
                    visible: panel.searchMode ? (chatController.searchHasMore && ! chatController.searchLoading) : (chatController.pinsHasMore && ! chatController.pinsLoading)
                    text: qsTr("Load more")
                    horizontalAlignment: HorizontalAlignment.Center
                    onClicked: {
                        if (panel.searchMode) {
                            chatController.requestMoreSearchResults();
                        } else {
                            chatController.requestMorePins();
                        }
                    }
                }
            }
        }
    }
}
