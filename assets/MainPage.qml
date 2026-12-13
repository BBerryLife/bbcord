import bb.cascades 1.4

Page {
    id: mainPage

    property variant navigationPane: null
    property variant activeContent: null
    property string activeContentType: ""
    property string activeServerId: ""

    // Tracks the chat page currently on top so main.qml's onGuildChannelsChanged()
    // can re-resolve a name that came back empty from a Hub-invoked open. Cleared on
    // backRequested; not used for the normal open path (name already known).
    property string activeChatChannelId: ""
    property string activeChatChannelName: ""
    property variant activeChatPage: null
    property string activeChatGuildId: ""

    function updateActiveChatChannelName(newName) {
        activeChatChannelName = newName;
        if (activeChatPage) {
            // ChatCard.qml's header label is bound to channelName, so this alone updates it.
            activeChatPage.channelName = newName;
        }
    }

    Container {
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }

        Container {
            preferredWidth: ui.du(12)
            verticalAlignment: VerticalAlignment.Fill
            background: Color.create("#111111")

            ListView {
                id: guildListView
                dataModel: mainPageController.serverDataModel
                verticalAlignment: VerticalAlignment.Fill

                function loadVisibleGuildIcon(guildId) {
                    mainPageController.loadGuildIcon(guildId);
                }

                onTriggered: {
                    var item = mainPageController.serverDataModel.data(indexPath);

                    if (item.type == "dm") {
                        mainPage.loadDmList();
                        mainPageController.selectHome();
                    } else if (item.type == "folder") {
                        mainPageController.toggleGuildFolder(item.id);
                    } else if (item.type == "server") {
                        mainPageController.selectGuild(item.id);
                        mainPage.loadServerList(item.id, item.name);
                    }
                }

                listItemComponents: [
                    // Two templates, so ordinary server rows do not carry the folder grid's
                    // ~20 controls while scrolling.
                    ListItemComponent {
                        type: ""

                        Container {
                            preferredWidth: ui.du(10)
                            preferredHeight: ui.du(10)
                            property string lastIconRequestId: ""
                            property bool selectedItem: ListItemData.active == true
                            property bool selectedServer: selectedItem && ListItemData.type == "server"
                            property bool folderItem: ListItemData.type == "folder"
                            property variant folderGuilds: folderItem ? ListItemData.guilds : []

                            topMargin: ui.du(1)
                            bottomMargin: ui.du(1)

                            background: selectedItem ? Color.create("#5865F2") : (folderItem ? Color.create("#2B2D31") : Color.create("#333333"))

                            layout: DockLayout {}

                            function requestIcon() {
                                if (lastIconRequestId == ListItemData.id) {
                                    return;
                                }
                                if (ListItemData.type == "server" && ListItemData.icon === "" && ListItemData.iconHash !== "") {
                                    lastIconRequestId = ListItemData.id;
                                    ListItem.view.loadVisibleGuildIcon(ListItemData.id);
                                } else if (ListItemData.type == "folder") {
                                    var guilds = ListItemData.guilds;
                                    if (!guilds) {
                                        return;
                                    }
                                    for (var i = 0; i < guilds.length && i < 4; ++i) {
                                        var guild = guilds[i];
                                        if (guild.icon === "" && guild.iconHash !== "") {
                                            ListItem.view.loadVisibleGuildIcon(guild.id);
                                        }
                                    }
                                }
                            }

                            onCreationCompleted: {
                                requestIcon();
                            }

                            ListItem.onDataChanged: {
                                if (lastIconRequestId != ListItemData.id) {
                                    requestIcon();
                                }
                            }

                            Container {
                                visible: ListItemData.icon !== ""
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                topPadding: selectedServer ? ui.du(0.5) : 0
                                bottomPadding: selectedServer ? ui.du(0.5) : 0
                                leftPadding: selectedServer ? ui.du(0.5) : 0
                                rightPadding: selectedServer ? ui.du(0.5) : 0

                                layout: DockLayout {}

                                ImageView {
                                    imageSource: ListItemData.icon
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    verticalAlignment: VerticalAlignment.Fill
                                    scalingMethod: ScalingMethod.AspectFit
                                }
                            }

                            Label {
                                text: ListItemData.initials

                                visible: ListItemData.icon === ""

                                horizontalAlignment: HorizontalAlignment.Center
                                verticalAlignment: VerticalAlignment.Center

                                textStyle.fontWeight: FontWeight.Bold
                                textStyle.fontSize: FontSize.Large
                            }

                            Container {
                                preferredWidth: ui.du(1.0)
                                preferredHeight: ui.du(4.0)
                                horizontalAlignment: HorizontalAlignment.Left
                                verticalAlignment: VerticalAlignment.Center
                                background: Color.create("#FFFFFF")
                                // White bar for any new message (unread or mentionCount > 0). The red badge below
                                // is layered on top of it for pings only.
                                visible: (ListItemData.type == "server" || ListItemData.type == "folder") && (ListItemData.unread == true || ListItemData.mentionCount > 0)
                            }

                            Container {
                                preferredWidth: ui.du(3)
                                preferredHeight: ui.du(3)
                                horizontalAlignment: HorizontalAlignment.Right
                                verticalAlignment: VerticalAlignment.Top
                                background: Color.create("#ED4245")
                                // Pings also get this red count badge, together with the white bar; both clear when mentionCount drops to 0.
                                visible: ListItemData.mentionCount > 0

                                layout: DockLayout {}

                                Label {
                                    text: ListItemData.mentionCount > 99 ? "99+" : ListItemData.mentionCount
                                    horizontalAlignment: HorizontalAlignment.Center
                                    verticalAlignment: VerticalAlignment.Center
                                    textStyle.color: Color.White
                                    textStyle.fontWeight: FontWeight.Bold
                                    textStyle.fontSize: FontSize.XXSmall
                                }
                            }

                        }
                    },
                    ListItemComponent {
                        type: "folder"

                        Container {
                            preferredWidth: ui.du(10)
                            preferredHeight: ui.du(10)
                            property string lastIconRequestId: ""
                            property bool selectedItem: ListItemData.active == true
                            property bool selectedServer: selectedItem && ListItemData.type == "server"
                            property bool folderItem: ListItemData.type == "folder"
                            property variant folderGuilds: folderItem ? ListItemData.guilds : []

                            topMargin: ui.du(1)
                            bottomMargin: ui.du(1)

                            background: selectedItem ? Color.create("#5865F2") : (folderItem ? Color.create("#2B2D31") : Color.create("#333333"))

                            layout: DockLayout {}

                            function requestIcon() {
                                if (lastIconRequestId == ListItemData.id) {
                                    return;
                                }
                                if (ListItemData.type == "server" && ListItemData.icon === "" && ListItemData.iconHash !== "") {
                                    lastIconRequestId = ListItemData.id;
                                    ListItem.view.loadVisibleGuildIcon(ListItemData.id);
                                } else if (ListItemData.type == "folder") {
                                    var guilds = ListItemData.guilds;
                                    if (!guilds) {
                                        return;
                                    }
                                    for (var i = 0; i < guilds.length && i < 4; ++i) {
                                        var guild = guilds[i];
                                        if (guild.icon === "" && guild.iconHash !== "") {
                                            ListItem.view.loadVisibleGuildIcon(guild.id);
                                        }
                                    }
                                }
                            }

                            onCreationCompleted: {
                                requestIcon();
                            }

                            ListItem.onDataChanged: {
                                if (lastIconRequestId != ListItemData.id) {
                                    requestIcon();
                                }
                            }

                            Container {
                                
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                topPadding: ui.du(0.5)
                                bottomPadding: ui.du(0.5)
                                leftPadding: ui.du(0.5)
                                rightPadding: ui.du(0.5)

                                layout: DockLayout {}

                                Container {
                                    visible: ListItemData.expanded == true
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    verticalAlignment: VerticalAlignment.Fill

                                    layout: DockLayout {}

                                    ImageView {
                                        imageSource: "asset:///images/icons/ic_folder_color.png"
                                        horizontalAlignment: HorizontalAlignment.Fill
                                        verticalAlignment: VerticalAlignment.Fill
                                        scalingMethod: ScalingMethod.AspectFit
                                        preferredWidth: ui.du(8)
                                        preferredHeight: ui.du(8)
                                    }
                                }

                                Container {
                                    visible: ListItemData.expanded != true
                                    horizontalAlignment: HorizontalAlignment.Fill
                                    verticalAlignment: VerticalAlignment.Fill

                                    layout: StackLayout {
                                        orientation: LayoutOrientation.TopToBottom
                                    }

                                    Container {
                                        horizontalAlignment: HorizontalAlignment.Fill
                                        verticalAlignment: VerticalAlignment.Fill
                                        layout: StackLayout {
                                            orientation: LayoutOrientation.LeftToRight
                                        }

                                        Container {
                                            preferredWidth: ui.du(4.25)
                                            preferredHeight: ui.du(4.25)
                                            rightMargin: ui.du(0.25)
                                            background: Color.create("#5865F2")
                                            layout: DockLayout {}

                                            ImageView {
                                                imageSource: folderGuilds.length > 0 ? folderGuilds[0].icon : ""
                                                visible: folderGuilds.length > 0 && folderGuilds[0].icon !== ""
                                                horizontalAlignment: HorizontalAlignment.Fill
                                                verticalAlignment: VerticalAlignment.Fill
                                                scalingMethod: ScalingMethod.AspectFit
                                            }

                                            Label {
                                                text: folderGuilds.length > 0 ? folderGuilds[0].initials : ""
                                                visible: folderGuilds.length > 0 && folderGuilds[0].icon === ""
                                                horizontalAlignment: HorizontalAlignment.Center
                                                verticalAlignment: VerticalAlignment.Center
                                                textStyle.fontWeight: FontWeight.Bold
                                                textStyle.fontSize: FontSize.XXSmall
                                            }
                                        }

                                        Container {
                                            preferredWidth: ui.du(4.25)
                                            preferredHeight: ui.du(4.25)
                                            leftMargin: ui.du(0.25)
                                            background: Color.create("#5865F2")
                                            layout: DockLayout {}

                                            ImageView {
                                                imageSource: folderGuilds.length > 1 ? folderGuilds[1].icon : ""
                                                visible: folderGuilds.length > 1 && folderGuilds[1].icon !== ""
                                                horizontalAlignment: HorizontalAlignment.Fill
                                                verticalAlignment: VerticalAlignment.Fill
                                                scalingMethod: ScalingMethod.AspectFit
                                            }

                                            Label {
                                                text: folderGuilds.length > 1 ? folderGuilds[1].initials : ""
                                                visible: folderGuilds.length > 1 && folderGuilds[1].icon === ""
                                                horizontalAlignment: HorizontalAlignment.Center
                                                verticalAlignment: VerticalAlignment.Center
                                                textStyle.fontWeight: FontWeight.Bold
                                                textStyle.fontSize: FontSize.XXSmall
                                            }
                                        }
                                    }

                                    Container {
                                        horizontalAlignment: HorizontalAlignment.Fill
                                        verticalAlignment: VerticalAlignment.Fill
                                        topMargin: ui.du(0.5)
                                        layout: StackLayout {
                                            orientation: LayoutOrientation.LeftToRight
                                        }

                                        Container {
                                            preferredWidth: ui.du(4.25)
                                            preferredHeight: ui.du(4.25)
                                            rightMargin: ui.du(0.25)
                                            background: Color.create("#5865F2")
                                            layout: DockLayout {}

                                            ImageView {
                                                imageSource: folderGuilds.length > 2 ? folderGuilds[2].icon : ""
                                                visible: folderGuilds.length > 2 && folderGuilds[2].icon !== ""
                                                horizontalAlignment: HorizontalAlignment.Fill
                                                verticalAlignment: VerticalAlignment.Fill
                                                scalingMethod: ScalingMethod.AspectFit
                                            }

                                            Label {
                                                text: folderGuilds.length > 2 ? folderGuilds[2].initials : ""
                                                visible: folderGuilds.length > 2 && folderGuilds[2].icon === ""
                                                horizontalAlignment: HorizontalAlignment.Center
                                                verticalAlignment: VerticalAlignment.Center
                                                textStyle.fontWeight: FontWeight.Bold
                                                textStyle.fontSize: FontSize.XXSmall
                                            }
                                        }

                                        Container {
                                            preferredWidth: ui.du(4.25)
                                            preferredHeight: ui.du(4.25)
                                            leftMargin: ui.du(0.25)
                                            background: Color.create("#5865F2")
                                            layout: DockLayout {}

                                            ImageView {
                                                imageSource: folderGuilds.length > 3 ? folderGuilds[3].icon : ""
                                                visible: folderGuilds.length > 3 && folderGuilds[3].icon !== ""
                                                horizontalAlignment: HorizontalAlignment.Fill
                                                verticalAlignment: VerticalAlignment.Fill
                                                scalingMethod: ScalingMethod.AspectFit
                                            }

                                            Label {
                                                text: folderGuilds.length > 3 ? folderGuilds[3].initials : ""
                                                visible: folderGuilds.length > 3 && folderGuilds[3].icon === ""
                                                horizontalAlignment: HorizontalAlignment.Center
                                                verticalAlignment: VerticalAlignment.Center
                                                textStyle.fontWeight: FontWeight.Bold
                                                textStyle.fontSize: FontSize.XXSmall
                                            }
                                        }
                                    }
                                }
                            }

                            Container {
                                preferredWidth: ui.du(1.0)
                                preferredHeight: ui.du(4.0)
                                horizontalAlignment: HorizontalAlignment.Left
                                verticalAlignment: VerticalAlignment.Center
                                background: Color.create("#FFFFFF")
                                // White bar for any new message (unread or mentionCount > 0). The red badge below
                                // is layered on top of it for pings only.
                                visible: (ListItemData.type == "server" || ListItemData.type == "folder") && (ListItemData.unread == true || ListItemData.mentionCount > 0)
                            }

                            Container {
                                preferredWidth: ui.du(3)
                                preferredHeight: ui.du(3)
                                horizontalAlignment: HorizontalAlignment.Right
                                verticalAlignment: VerticalAlignment.Top
                                background: Color.create("#ED4245")
                                // Pings also get this red count badge, together with the white bar; both clear when mentionCount drops to 0.
                                visible: ListItemData.mentionCount > 0

                                layout: DockLayout {}

                                Label {
                                    text: ListItemData.mentionCount > 99 ? "99+" : ListItemData.mentionCount
                                    horizontalAlignment: HorizontalAlignment.Center
                                    verticalAlignment: VerticalAlignment.Center
                                    textStyle.color: Color.White
                                    textStyle.fontWeight: FontWeight.Bold
                                    textStyle.fontSize: FontSize.XXSmall
                                }
                            }

                        }
                    }
                ]

                function itemType(data, indexPath) {
                    // The grid template is only for folders that have no preview image yet.
                    return data.type == "folder" && data.icon === "" ? "folder" : "";
                }

                leftPadding: ui.du(1.0)
                topPadding: ui.du(1.0)
            }
        }

        Container {
            id: contentHost

            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill

            layout: StackLayout {}
        }
    }

    function openChat(channelId, guildId, channelName, isThread) {
        var page = chatCardDefinition.createObject();

        if (page) {
            // A chat opened on top of another one (thread, #mention) shares chatController,
            // so remember the one underneath and reload it when this page closes.
            var previousPage = mainPage.activeChatPage;
            var previousId = mainPage.activeChatChannelId;
            var previousGuildId = mainPage.activeChatGuildId;
            var previousName = mainPage.activeChatChannelName;
            page.threadsAvailable = guildId !== "" && isThread !== true;
            page.membersAvailable = guildId !== "";
            if (isThread === true) {
                chatController.markThreadChannel(channelId);
            }
            chatController.openChannel(channelId, guildId, channelName);
            page.channelName = channelName;
            // The header label binds to channelName, so page.channelName above is enough.
            page.compactMessageEnabled = settingsController.compactMessageEnabled;
            // Lets main.qml find this page later if channelName arrived empty (Hub invoke).
            mainPage.activeChatPage = page;
            mainPage.activeChatChannelId = channelId;
            mainPage.activeChatChannelName = channelName;
            mainPage.activeChatGuildId = guildId;
            page.threadsRequested.connect(function () {
                mainPage.openThreadList(channelId, guildId, page.channelName, false);
            });
            var applyCompact = function (enabled) {
                page.compactMessageEnabled = enabled;
            };
            settingsController.compactMessageEnabledChanged.connect(applyCompact);
            page.channelMentionRequested.connect(function (mentionedChannelId, mentionedChannelName, isForum) {
                // "#channel" mentions live in the same guild as the message. Forum/Media
                // channels have no messages: open their thread list like ServerList does.
                if (isForum) {
                    mainPage.openThreadList(mentionedChannelId, guildId, mentionedChannelName, true);
                } else {
                    mainPage.openChat(mentionedChannelId, guildId, mentionedChannelName);
                }
            });
            // Runs once whenever the chat page leaves the stack: by swipe (no back button any
            // more) or via backRequested. ChatCard.handlePopped() is called from main.qml's
            // onPopTransitionEnded.
            page.closed.connect(function () {
                settingsController.compactMessageEnabledChanged.disconnect(applyCompact);
                // Tell the C++ side the user left the channel (ChatController::closeChannel()/
                // AppStore::clearChannelSelection()), or later messages count as read live.
                if (previousPage && !previousPage.closeHandled) {
                    mainPage.activeChatPage = previousPage;
                    mainPage.activeChatChannelId = previousId;
                    mainPage.activeChatGuildId = previousGuildId;
                    mainPage.activeChatChannelName = previousName;
                    chatController.openChannel(previousId, previousGuildId, previousName);
                    previousPage.scrollToBottom();
                    return;
                }
                chatController.closeChannel();
                if (mainPage.activeChatPage === page) {
                    mainPage.activeChatPage = null;
                    mainPage.activeChatChannelId = "";
                    mainPage.activeChatChannelName = "";
                }
            });
            page.backRequested.connect(function () {
                if (mainPage.navigationPane) {
                    mainPage.navigationPane.pop();
                }
            });
            page.memberListRequested.connect(function () {
                var memberPage = channelMemberListDefinition.createObject();

                if (memberPage) {
                    // Use the live mainPage.activeChatChannelName: a Hub-opened chat's name may have
                    // self-healed since openChat().
                    var resolvedChannelName = mainPage.activeChatChannelName !== ""
                        ? mainPage.activeChatChannelName : channelName;
                    memberPage.channelId = channelId;
                    memberPage.guildId = guildId;
                    memberPage.channelName = resolvedChannelName;
                    memberPage.title = "Members #" + resolvedChannelName;
                    memberPage.backRequested.connect(function () {
                        if (mainPage.navigationPane) {
                            mainPage.navigationPane.pop();
                        }
                    });
                    if (mainPage.navigationPane) {
                        mainPage.navigationPane.push(memberPage);
                    }
                    // createObject() runs ChannelMemberList.qml's onCreationCompleted() before the
                    // properties are assigned (channelId/guildId still empty), so its
                    // requestMemberList() returns early. Call it again explicitly here.
                    memberPage.requestMemberListNow();
                } else {
                    console.log("Could not create ChannelMemberList.qml");
                }
            });
            if (mainPage.navigationPane) {
                mainPage.navigationPane.push(page);
            }
        } else {
            console.log("Could not create ChatCard.qml");
        }
    }

    function replaceContent(content) {
        if (activeContent) {
            contentHost.remove(activeContent);
            activeContent.destroy();
        }

        activeContent = content;
        contentHost.add(activeContent);
    }

    function loadDmList() {
        mainPageController.selectHome();

        if (activeContentType == "dm") {
            return;
        }

        var page = dmListDefinition.createObject();

        if (page) {
            page.dmSelected.connect(function (channelId, channelName) {
                mainPage.openChat(channelId, "", channelName);
            });
            replaceContent(page);
            activeContentType = "dm";
            activeServerId = "";
        } else {
            console.log("Could not create DmList.qml");
        }
    }

    // Shared by the chat header's threads button and direct taps on forum/media channels
    // in ServerList (they have no messages; each post is a thread).
    function openThreadList(channelId, guildId, channelName, isForum) {
        var threadPage = threadListDefinition.createObject();

        if (threadPage) {
            threadPage.channelId = channelId;
            threadPage.guildId = guildId;
            threadPage.channelName = channelName;
            threadPage.isForum = isForum;
            threadPage.backRequested.connect(function () {
                threadPage.cleanup();
                if (mainPage.navigationPane) {
                    mainPage.navigationPane.pop();
                }
            });
            threadPage.threadSelected.connect(function (threadId, threadName) {
                threadPage.cleanup();
                if (mainPage.navigationPane) {
                    mainPage.navigationPane.pop();
                }
                // Opens a thread like a regular channel: ChatController only needs a valid
                // channelId (AppStore::selectChannel() does no lookup), so openChat() is reused.
                mainPage.openChat(threadId, guildId, threadName, true);
            });
            if (mainPage.navigationPane) {
                mainPage.navigationPane.push(threadPage);
            }
            // createObject() runs ThreadList.qml's onCreationCompleted() before the properties
            // are assigned, so it is called again here after channelId is set.
            threadPage.requestThreadsNow();
        } else {
            console.log("Could not create ThreadList.qml");
        }
    }

    function loadServerList(serverId, serverName) {
        if (activeContentType == "server" && activeServerId == serverId) {
            return;
        }

        var page = serverListDefinition.createObject();

        if (page) {
            page.serverId = serverId;
            page.serverName = serverName;
            page.channelSelected.connect(function (channelId, guildId, channelName) {
                mainPage.openChat(channelId, guildId, channelName);
            });
            page.forumChannelSelected.connect(function (channelId, guildId, channelName) {
                mainPage.openThreadList(channelId, guildId, channelName, true);
            });
            replaceContent(page);
            activeContentType = "server";
            activeServerId = serverId;
        } else {
            console.log("Could not create ServerList.qml");
        }
    }

    onCreationCompleted: {
        loadDmList();
        mainPageController.loadMainData();
    }

    attachedObjects: [
        ComponentDefinition {
            id: chatCardDefinition
            source: "asset:///ChatCard.qml"
        },
        ComponentDefinition {
            id: channelMemberListDefinition
            source: "asset:///ChannelMemberList.qml"
        },
        ComponentDefinition {
            id: threadListDefinition
            source: "asset:///ThreadList.qml"
        },
        ComponentDefinition {
            id: serverListDefinition
            source: "asset:///ServerList.qml"
        },
        ComponentDefinition {
            id: dmListDefinition
            source: "asset:///DmList.qml"
        }
    ]
}
