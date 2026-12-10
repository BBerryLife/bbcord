import bb.cascades 1.4
import QtQuick 1.0

// Thread list of a forum/media or text channel, kept in an ArrayDataModel;
// no dedicated C++ controller needed.
Page {
	id: threadListPage

	property string channelId: ""
	property string guildId: ""
	property string channelName: "general"
	// True for forum/media channels, false for threads of a text/announcement channel.
	property bool isForum: true

	// Explicit property instead of "visible: threadDataModel.size() === 0": bindings
	// do not re-evaluate on append()/clear(), only on properties with NOTIFY signals.
	// Updated after every mergeThreads().
	property int threadCount: 0

	// Guard against the page being popped some other way (e.g. hardware back)
	// without cleanup(); set false in cleanup() and checked at the top of reload().
	property bool _isActive: true

	// Threads come from the gateway cache (only what Discord pushes) and from REST
	// threads/search (active + archived, 25 per page). Both are merged straight into
	// threadDataModel: only unknown ids are added, the list is never cleared.
	//
	// Loading is one request at a time:
	//  0: first "last_message_time" page
	//  1: first "creation_time" page (also lists posts nobody replied to)
	//  2: rest of "last_message_time"
	//  3: rest of "creation_time", only while the total is not reached
	property int phase: 0
	property int mainOffset: 0
	property bool mainHasMore: false
	property int creationOffset: 0
	property bool creationHasMore: false
	property int searchTotal: 0
	property bool searchLoading: false
	property bool autoFill: false
	property int failures: 0
	property bool incomplete: false

	signal backRequested()
	signal threadSelected(string threadId, string threadName)

	actionBarVisibility: ChromeVisibility.Hidden

	titleBar: TitleBar {
		id: titleBar
		title: (threadListPage.isForum ? qsTr("Forums #") : qsTr("Threads #")) + threadListPage.channelName
		visibility: ChromeVisibility.Visible

		dismissAction: ActionItem {
			imageSource: "asset:///images/icons/caret-left.png"

			onTriggered: {
				threadListPage.backRequested()
			}
		}
	}

	attachedObjects: [
		ArrayDataModel {
			id: threadDataModel
		},
		// Pause between pages; longer after a failure.
		Timer {
			id: nextPageTimer
			interval: 600
			repeat: false
			onTriggered: {
				threadListPage.requestPage()
			}
		},
		// A failed REST page emits no signal: retry it, then give up and offer the button.
		Timer {
			id: pendingWatchdog
			interval: 12000
			repeat: false
			onTriggered: {
				threadListPage.searchLoading = false
				threadListPage.failures = threadListPage.failures + 1
				if (threadListPage.failures >= 3) {
					threadListPage.autoFill = false
				} else {
					threadListPage.scheduleNext(2000 * threadListPage.failures)
				}
			}
		}
	]

	// Snowflakes are decimal strings: compare length first (Number loses precision).
	function compareSnowflakes(a, b) {
		if (a.length !== b.length) {
			return a.length - b.length
		}
		if (a === b) {
			return 0
		}
		return a < b ? -1 : 1
	}

	// Most recent activity: last message, else creation (the thread id).
	function activityKey(thread) {
		if (thread.lastMessageId !== undefined && thread.lastMessageId !== "") {
			return thread.lastMessageId
		}
		return thread.id
	}

	// Adds only unknown threads. While the first pages load (sorted = true) they go to
	// their sorted position; later they are appended so rows on screen do not move.
	// A thread newer than the top row always goes on top.
	function mergeThreads(threads, sorted) {
		var known = {}
		for (var i = 0; i < threadDataModel.size(); ++i) {
			known[threadDataModel.value(i).id] = true
		}
		var fresh = []
		for (var j = 0; j < threads.length; ++j) {
			if (known[threads[j].id] !== true) {
				known[threads[j].id] = true
				fresh.push(threads[j])
			}
		}
		fresh.sort(function (a, b) {
			return threadListPage.compareSnowflakes(threadListPage.activityKey(b), threadListPage.activityKey(a))
		})
		var topKey = threadDataModel.size() > 0 ? threadListPage.activityKey(threadDataModel.value(0)) : ""
		var topIndex = 0
		for (var k = 0; k < fresh.length; ++k) {
			var key = threadListPage.activityKey(fresh[k])
			if (sorted) {
				var pos = 0
				while (pos < threadDataModel.size() && threadListPage.compareSnowflakes(threadListPage.activityKey(threadDataModel.value(pos)), key) > 0) {
					++pos
				}
				threadDataModel.insert(pos, fresh[k])
			} else if (topKey !== "" && threadListPage.compareSnowflakes(key, topKey) > 0) {
				threadDataModel.insert(topIndex++, fresh[k])
			} else {
				threadDataModel.append(fresh[k])
			}
		}
		threadListPage.threadCount = threadDataModel.size()
		threadListPage.incomplete = threadListPage.searchTotal > threadListPage.threadCount
	}

	// Gateway cache: on open and whenever it changes.
	function reload() {
		if (!threadListPage._isActive || threadListPage.channelId === "") {
			return
		}
		threadListPage.mergeThreads(discordClient.threadsForChannel(threadListPage.channelId), threadListPage.phase < 2)
	}

	onCreationCompleted: {
		// channelId is not assigned yet here; MainPage.qml calls requestThreadsNow().
		appStore.channelThreadsChanged.connect(threadListPage.reload)
		discordClient.threadSearchLoaded.connect(threadListPage.onThreadSearchResult)
	}

	// Called before MainPage.qml pops the page, and by main.qml (handlePopped) after a swipe.
	function cleanup() {
		if (!threadListPage._isActive) {
			return
		}
		threadListPage._isActive = false
		threadListPage.autoFill = false
		nextPageTimer.stop()
		pendingWatchdog.stop()
		appStore.channelThreadsChanged.disconnect(threadListPage.reload)
		discordClient.threadSearchLoaded.disconnect(threadListPage.onThreadSearchResult)
	}

	function handlePopped() {
		threadListPage.cleanup()
	}

	function requestThreadsNow() {
		threadDataModel.clear()
		threadListPage.phase = 0
		threadListPage.mainOffset = 0
		threadListPage.mainHasMore = false
		threadListPage.creationOffset = 0
		threadListPage.creationHasMore = false
		threadListPage.searchTotal = 0
		threadListPage.failures = 0
		reload()
		if (threadListPage.channelId === "") {
			return
		}
		threadListPage.autoFill = true
		threadListPage.requestPage()
	}

	function usesCreationSort() {
		return threadListPage.phase === 1 || threadListPage.phase === 3
	}

	function requestPage() {
		if (!threadListPage._isActive || !threadListPage.autoFill || threadListPage.searchLoading) {
			return
		}
		var byCreation = threadListPage.usesCreationSort()
		threadListPage.searchLoading = true
		pendingWatchdog.start()
		discordClient.requestThreadSearch(threadListPage.channelId,
			byCreation ? threadListPage.creationOffset : threadListPage.mainOffset,
			byCreation ? "creation_time" : "last_message_time")
	}

	function scheduleNext(delay) {
		nextPageTimer.stop()
		nextPageTimer.interval = delay
		nextPageTimer.start()
	}

	// Resume after repeated failures, from the page that failed.
	function loadMoreThreads() {
		threadListPage.failures = 0
		threadListPage.autoFill = true
		threadListPage.requestPage()
	}

	function onThreadSearchResult(channelId, threads, hasMore, offset, sortBy, totalResults) {
		if (!threadListPage._isActive || channelId !== threadListPage.channelId) {
			return
		}
		if (totalResults > threadListPage.searchTotal) {
			threadListPage.searchTotal = totalResults
		}
		threadListPage.mergeThreads(threads, threadListPage.phase < 2)

		// A late answer to a retried page is merged above but must not advance paging.
		var byCreation = threadListPage.usesCreationSort()
		if (sortBy !== (byCreation ? "creation_time" : "last_message_time")
				|| offset !== (byCreation ? threadListPage.creationOffset : threadListPage.mainOffset)) {
			return
		}
		pendingWatchdog.stop()
		threadListPage.searchLoading = false
		threadListPage.failures = 0

		var more = hasMore && threads.length > 0
		if (byCreation) {
			threadListPage.creationOffset = offset + threads.length
			threadListPage.creationHasMore = more
		} else {
			threadListPage.mainOffset = offset + threads.length
			threadListPage.mainHasMore = more
		}

		if (threadListPage.phase === 0) {
			threadListPage.phase = 1
		} else if (threadListPage.phase === 1) {
			threadListPage.phase = 2
		}
		if (threadListPage.phase === 2 && !threadListPage.mainHasMore) {
			threadListPage.phase = 3
		}
		var complete = threadListPage.searchTotal > 0 && threadListPage.threadCount >= threadListPage.searchTotal
		if (complete || (threadListPage.phase === 3 && !threadListPage.creationHasMore)) {
			threadListPage.autoFill = false
			return
		}
		threadListPage.scheduleNext(600)
	}

	Container {
		horizontalAlignment: HorizontalAlignment.Fill
		verticalAlignment: VerticalAlignment.Fill

		// Container bottomPadding: in a StackLayout a child's margin only spaces it from
		// siblings, so the Button's bottomMargin had no effect at the container edge.
		// The Button's own margins still give top spacing.
		bottomPadding: ui.du(1.5)

		layout: StackLayout {}

		Label {
			text: threadListPage.searchLoading ? qsTr("Loading threads...") : qsTr("No threads in this channel")
			horizontalAlignment: HorizontalAlignment.Center
			verticalAlignment: VerticalAlignment.Center
			textStyle.color: Color.create("#88ffffff")
			visible: threadListPage.threadCount === 0
		}

		ListView {
			id: threadList
			dataModel: threadDataModel
			horizontalAlignment: HorizontalAlignment.Fill
			verticalAlignment: VerticalAlignment.Fill
			visible: threadListPage.threadCount > 0
			layoutProperties: StackLayoutProperties {
				spaceQuota: 1.0
			}

			// ListItemComponent has no onTouch; use ListView.onTriggered like ServerList.qml,
			// ChatCard.qml and DmList.qml.
			onTriggered: {
				var item = threadDataModel.data(indexPath);
				threadListPage.threadSelected(item.id, item.name);
			}

			listItemComponents: [
				ListItemComponent {
					Container {
						horizontalAlignment: HorizontalAlignment.Fill
						leftPadding: ui.du(2.0)
						rightPadding: ui.du(2.0)
						topPadding: ui.du(1.0)
						bottomPadding: ui.du(1.0)

						layout: StackLayout {
							orientation: LayoutOrientation.LeftToRight
						}

						ImageView {
							imageSource: "asset:///images/icons/ic_chat_multiperson.png"
							verticalAlignment: VerticalAlignment.Center
							rightMargin: ui.du(1.5)
							minWidth: ui.du(3.0)
							minHeight: ui.du(3.0)
						}

						Label {
							text: ListItemData.name
							verticalAlignment: VerticalAlignment.Center
							horizontalAlignment: HorizontalAlignment.Fill
							layoutProperties: StackLayoutProperties {
								spaceQuota: 1.0
							}
						}
					}
				}
			]
		}

		// Stays in place while loading so the list does not resize between pages.
		Button {
			text: (threadListPage.autoFill ? qsTr("Loading...") : qsTr("Load more threads"))
				+ (threadListPage.searchTotal > 0 ? " (" + threadListPage.threadCount + " / " + threadListPage.searchTotal + ")" : "")
			horizontalAlignment: HorizontalAlignment.Center
			topMargin: ui.du(1.0)
			enabled: !threadListPage.autoFill
			visible: threadListPage.autoFill || threadListPage.incomplete

			onClicked: {
				threadListPage.loadMoreThreads()
			}
		}
	}
}
