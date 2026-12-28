import bb.cascades 1.4

// Release history, newest first. Add new versions to the top of releases() in onCreationCompleted.
Sheet {
    id: changeLogSheet

    onClosed: changeLogSheet.destroy()

    onCreationCompleted: {
        var releases = [
            {
                version: "1.0.5",
                date: qsTr("In development"),
                changes: [
                    "Emoji picker with server emoji, opened from the input bar",
                    "Emoji picker now uses Discord's own emoji artwork (Twemoji)",
                    "Emoji from all your servers, with the ones that need Nitro dimmed",
                    "Trackpad focus no longer lands on the chat header on square screen devices",
                    "Server emoji are fetched ahead of time, so they show up sooner",
                    "Channel menu with Show Members and Search",
                    "Search for messages inside a channel",
                    "Pinned messages panel",
                    "Jump to any message, including old ones",
                    "Unread badges stay in sync with your other devices",
                    "View your backup codes from Settings",
                    "Check for updates opens BlackBerry World, Bar Installer or the GitHub releases page",
                    "This change log"
                ]
            },
            {
                version: "1.0.4",
                date: "2026-11-22",
                changes: [
                    "Background service keeps DMs and mentions coming to the Hub while the app is closed",
                    "Mark Read, Mark Unread and Delete work from the Hub without opening the app",
                    "Reply action on Hub notifications",
                    "Notification sound and alert while the app is minimized",
                    "Role-colored names and server nicknames in chat",
                    "Typing indicators, both yours and other people's",
                    "Messages you read are marked as read on Discord",
                    "Warning before the first message in an empty DM, to avoid spam flags",
                    "Safer, paced message sending with no duplicate sends",
                    "Member join messages shown as a compact line",
                    "Tappable channel mentions",
                    "Custom emoji shown inline within text",
                    "Thread lists load every active and archived thread",
                    "TLS certificates are now verified",
                    "Smarter reconnects that resume your session",
                    "Shorter reply previews and a clearer jump highlight",
                    "Log export includes the background service log",
                    "Refreshed Hub icons and a single clean notification sound",
                    "Fixed failed messages spinning forever",
                    "Fixed blank member join bubbles",
                    "Fixed the Hub's Delete button launching the app"
                ]
            },
            {
                version: "1.0.3",
                date: "2026-09-28",
                changes: [
                    "Custom emoji support",
                    "Channels you cannot view are hidden",
                    "Tap a reply preview to jump to the original message",
                    "Messages that mention you are highlighted in yellow",
                    "Tap a Hub item to open its chat",
                    "Better Hub notifications, with names and attachment labels",
                    "Roles update live without reopening the server",
                    "More accurate unread state and clearer channel list",
                    "New connecting and connected sounds",
                    "Fixed unread indicators and mention badges not clearing",
                    "Fixed blank chat titles when opening from the Hub",
                    "Fixed image previews not loading",
                    "Fixed duplicate or missing emoji in emoji-only messages"
                ]
            },
            {
                version: "1.0.2",
                date: "2026-09-08",
                changes: [
                    "Email and password login with multi-factor authentication",
                    "BlackBerry Hub integration",
                    "Channel member list with online and offline sections",
                    "Forum channels and threads",
                    "Sound for new messages",
                    "Log export for easier debugging",
                    "Send button in the chat input bar",
                    "Fewer Discord request timeouts",
                    "Hub icons no longer linger after reinstalling",
                    "Fixed the login button staying disabled",
                    "Fixed avatars being replaced by placeholders"
                ]
            },
            {
                version: "1.0.1",
                date: "2026-06-14",
                changes: [
                    "Server folders",
                    "Compact message mode",
                    "Image preview with gestures and saving",
                    "Settings page, including custom Discord API endpoints",
                    "Cache management",
                    "Update check in About",
                    "Full direct message list",
                    "Highlight for the selected server",
                    "Better channel list, chat layout and server ordering",
                    "Fixed images not loading, shutdown hangs and memory growth"
                ]
            },
            {
                version: "1.0.0",
                date: "2026-06-10",
                changes: [
                    "First release of BBCord by michioxd"
                ]
            }
        ];
        for (var i = 0; i < releases.length; ++ i) {
            var release = releases[i];
            logModel.append({
                    "type": "release",
                    "title": "Version " + release.version,
                    "subtitle": release.date
                });
            for (var j = 0; j < release.changes.length; ++ j) {
                logModel.append({
                        "type": "change",
                        "text": release.changes[j]
                    });
            }
        }
    }

    Page {
        titleBar: TitleBar {
            title: qsTr("Change log")
            dismissAction: ActionItem {
                imageSource: "asset:///images/icons/caret-left.png"
                onTriggered: changeLogSheet.close()
            }
        }

        ListView {
            scrollRole: ScrollRole.Main
            dataModel: ArrayDataModel {
                id: logModel
            }
            function itemType(data, indexPath) {
                return data.type;
            }
            listItemComponents: [
                ListItemComponent {
                    type: "release"
                    Header {
                        title: ListItemData.title
                        subtitle: ListItemData.subtitle
                    }
                },
                ListItemComponent {
                    type: "change"
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        leftPadding: ui.du(2.5)
                        rightPadding: ui.du(2.0)
                        topPadding: ui.du(1.0)
                        bottomPadding: ui.du(1.0)
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }

                        Label {
                            text: "\u2022"
                            textStyle.color: Color.White
                            textStyle.fontSize: FontSize.Large
                            textStyle.fontWeight: FontWeight.Bold
                            verticalAlignment: VerticalAlignment.Top
                            topMargin: 0
                            bottomMargin: 0
                        }

                        Label {
                            text: ListItemData.text
                            multiline: true
                            verticalAlignment: VerticalAlignment.Top
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                        }
                    }
                }
            ]
        }
    }
}
