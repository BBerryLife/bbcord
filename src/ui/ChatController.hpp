#ifndef ChatController_HPP_
#define ChatController_HPP_

#include "../core/client/MessageCache.hpp"
#include <QHash>
#include <QObject>
#include <QSet>
#include <QMap>
#include <QTimer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <bb/cascades/ArrayDataModel>
#include <bb/cascades/DataModel>

class AppStore;
class AttachmentImageCacheWorker;
class DiscordClient;
class QThread;

class ChatController : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString currentChannelId READ currentChannelId NOTIFY
                 currentChannelChanged)
  Q_PROPERTY(
      QString currentGuildId READ currentGuildId NOTIFY currentChannelChanged)
  Q_PROPERTY(QString currentChannelName READ currentChannelName NOTIFY
                 currentChannelChanged)
  // "Alice is typing..." text for the open chat; empty when nobody is typing.
  Q_PROPERTY(QString typingText READ typingText NOTIFY typingTextChanged)
  Q_PROPERTY(bool hasPendingAttachment READ hasPendingAttachment NOTIFY
                 pendingAttachmentChanged)
  Q_PROPERTY(QString pendingAttachmentName READ pendingAttachmentName NOTIFY
                 pendingAttachmentChanged)
  Q_PROPERTY(QString pendingAttachmentPreview READ pendingAttachmentPreview
                 NOTIFY pendingAttachmentChanged)
  Q_PROPERTY(bool pendingAttachmentIsImage READ pendingAttachmentIsImage NOTIFY
                 pendingAttachmentChanged)
  Q_PROPERTY(QString pendingAttachmentError READ pendingAttachmentError NOTIFY
                 pendingAttachmentChanged)
  Q_PROPERTY(bb::cascades::DataModel *pendingAttachmentsModel READ
                 pendingAttachmentsModel NOTIFY pendingAttachmentChanged)
  Q_PROPERTY(bb::cascades::DataModel *chatDataModel READ chatDataModel NOTIFY
                 chatDataModelChanged)
  // Pinned messages of the open channel, filled when the pins panel opens.
  Q_PROPERTY(bb::cascades::DataModel *pinnedDataModel READ pinnedDataModel
                 CONSTANT)
  Q_PROPERTY(bool pinsLoading READ pinsLoading NOTIFY pinsStateChanged)
  Q_PROPERTY(bool pinsHasMore READ pinsHasMore NOTIFY pinsStateChanged)
  // Error or empty-list text for the pins panel; empty when there is nothing to say.
  Q_PROPERTY(QString pinsStatus READ pinsStatus NOTIFY pinsStateChanged)

  // Results of the in-channel message search (server side), newest first.
  Q_PROPERTY(bb::cascades::DataModel *searchDataModel READ searchDataModel
                 CONSTANT)
  Q_PROPERTY(bool searchLoading READ searchLoading NOTIFY searchStateChanged)
  Q_PROPERTY(bool searchHasMore READ searchHasMore NOTIFY searchStateChanged)
  Q_PROPERTY(QString searchStatus READ searchStatus NOTIFY searchStateChanged)

  // Emoji panel: one tab per usable server, and the emoji of the selected one.
  Q_PROPERTY(bb::cascades::DataModel *emojiTabsModel READ emojiTabsModel
                 CONSTANT)
  Q_PROPERTY(bb::cascades::DataModel *emojiGridModel READ emojiGridModel
                 CONSTANT)

  // True while the list shows a window of older history (after a jump).
  Q_PROPERTY(bool viewingHistory READ viewingHistory NOTIFY historyChanged)

public:
  bool viewingHistory() const { return m_viewingHistory; }
  // Shows the message, loading the history around it if needed.
  Q_INVOKABLE void jumpToMessage(const QString &messageId);
  Q_INVOKABLE void returnToLatest();
  Q_INVOKABLE void requestNewerMessages();
  // The header bell, per channel. Off = no ping and no Hub item; badges stay.
  Q_INVOKABLE bool channelNotificationsEnabled(const QString &channelId) const;
  Q_INVOKABLE void setChannelNotificationsEnabled(const QString &channelId,
                                                  bool enabled);
  Q_INVOKABLE void markThreadChannel(const QString &channelId);

  explicit ChatController(DiscordClient *client, AppStore *store,
                          QObject *parent = 0);
  ~ChatController();

  QString currentChannelId() const;
  QString currentGuildId() const;
  QString currentChannelName() const;
  QString typingText() const { return m_typingText; }
  bool hasPendingAttachment() const;
  QString pendingAttachmentName() const;
  QString pendingAttachmentPreview() const;
  bool pendingAttachmentIsImage() const;
  QString pendingAttachmentError() const;
  bb::cascades::DataModel *pendingAttachmentsModel() const;
  bb::cascades::DataModel *chatDataModel() const;

  bb::cascades::DataModel *pinnedDataModel() const;
  bool pinsLoading() const { return m_pinsLoading; }
  bool pinsHasMore() const { return m_pinsHasMore; }
  QString pinsStatus() const { return m_pinsStatus; }

  // Reloads the first page / appends the next one.
  Q_INVOKABLE void requestPins();
  Q_INVOKABLE void requestMorePins();
  bb::cascades::DataModel *searchDataModel() const;
  bool searchLoading() const { return m_searchLoading; }
  bool searchHasMore() const { return m_searchHasMore; }
  QString searchStatus() const { return m_searchStatus; }
  // Searches the whole history of the open channel on Discord.
  Q_INVOKABLE void searchMessages(const QString &query);
  Q_INVOKABLE void requestMoreSearchResults();
  Q_INVOKABLE void clearSearch();

  bb::cascades::DataModel *emojiTabsModel() const;
  bb::cascades::DataModel *emojiGridModel() const;
  // Rebuilds the tabs for the open channel (call when the panel opens).
  Q_INVOKABLE void prepareEmojiPanel();
  // "" selects the built-in (system font) emoji.
  Q_INVOKABLE void selectEmojiGuild(const QString &guildId);
  // Queues one grid image; only a few download at a time.
  Q_INVOKABLE void loadEmojiImage(const QString &url);
  // Returns the ":name:" text to type; sending turns it into Discord's token.
  Q_INVOKABLE QString useCustomEmoji(const QString &id, const QString &name,
                                     bool animated);

  Q_INVOKABLE void openChannel(const QString &channelId, const QString &guildId,
                               const QString &channelName);
  Q_INVOKABLE void closeChannel();
  Q_INVOKABLE QVariantList currentMessages() const;
  Q_INVOKABLE QVariantList messagesForChannel(const QString &channelId) const;
  Q_INVOKABLE bool isInitialLoaded() const;
  // True when the open channel is a DM / group DM (no guild) whose history has loaded and is
  // empty, i.e. the next message would be the first one in that conversation. Discord's spam
  // filter is strictest on exactly that, so the UI warns before sending it.
  Q_INVOKABLE bool needsEmptyDmWarning() const;
  Q_INVOKABLE bool isLoadingInitial() const;
  Q_INVOKABLE bool isLoadingBefore() const;
  Q_INVOKABLE bool hasMoreBefore() const;
  Q_INVOKABLE QString oldestMessageId() const;
  Q_INVOKABLE QString newestMessageId() const;
  // Public wrapper around chatDataModelIndexForMessage() for the jump to a replied-to
  // message (see ChatCard.qml's scrollToMessage()). Returns -1 if the message is not
  // loaded; treat that as "cannot jump yet".
  Q_INVOKABLE int indexForMessage(const QString &messageId) const;

  Q_INVOKABLE void requestInitialMessages();
  Q_INVOKABLE void requestOlderMessages();
  Q_INVOKABLE bool setPendingAttachment(const QString &filePath);
  Q_INVOKABLE int addPendingAttachments(const QVariantList &filePaths);
  Q_INVOKABLE void removePendingAttachment(int index);
  Q_INVOKABLE void clearPendingAttachment();
  // Call while the user is composing; sends a throttled "typing" ping like the
  // official client does (roughly every 8 s while text is being entered).
  Q_INVOKABLE void notifyTyping();
  // Debounced read-state ack of the newest message in the open channel. Does nothing while
  // the app is not on screen. Called on new messages and when the app returns to the front.
  Q_INVOKABLE void scheduleAck();
  Q_INVOKABLE QString sendMessage(const QString &content,
                                  const QString &replyMessageId,
                                  const QString &replyAuthor,
                                  const QString &replyMessage);
  Q_INVOKABLE void editMessage(const QString &messageId,
                               const QString &content);
  Q_INVOKABLE void deleteMessage(const QString &messageId);
  Q_INVOKABLE void markPendingFailed(const QString &messageId);
  Q_INVOKABLE void copyText(const QString &text);
  Q_INVOKABLE void openAttachment(const QString &url);
  Q_INVOKABLE QString avatarSource(const QString &userId,
                                   const QString &avatarHash);
  Q_INVOKABLE QString cachedImageSource(const QString &url);
  Q_INVOKABLE void requestCachedImage(const QString &url);
  Q_INVOKABLE void cancelCachedImage(const QString &url);

Q_SIGNALS:
  void currentChannelChanged();
  void typingTextChanged();
  void pendingAttachmentChanged();
  void chatDataModelChanged();
  void attachmentImageCached(const QString &url, const QString &imageSource);
  void attachmentImageFailed(const QString &url);
  void initialMessagesRequested(const QString &channelId,
                                const QString &guildId);
  void olderMessagesRequested(const QString &channelId,
                              const QString &beforeMessageId);
  void sendMessageRequested(const QString &channelId, const QString &content,
                            const QString &nonce, const QString &replyMessageId,
                            const QStringList &attachmentPaths);
  void typingRequested(const QString &channelId);
  void pinsStateChanged();
  void searchStateChanged();
  void searchRequested(const QString &guildId, const QString &channelId,
                       const QString &query, int offset);
  void historyChanged();
  void messageJumpReady(const QString &messageId);
  void historyRequested(const QString &channelId, const QString &cursor);
  void pinsRequested(const QString &channelId, const QString &beforePinnedAt);
  void ackRequested(const QString &channelId, const QString &messageId);
  void editMessageRequested(const QString &channelId, const QString &messageId,
                            const QString &content);
  void deleteMessageRequested(const QString &channelId,
                              const QString &messageId);

private Q_SLOTS:
  void onChannelHistoryLoaded(const QString &channelId, const QString &cursor,
                              const QVariantList &messages);
  void onChannelHistoryFailed(const QString &channelId, const QString &message);
  void onChannelPinsLoaded(const QString &channelId,
                           const QString &beforePinnedAt,
                           const QVariantList &messages, bool hasMore,
                           const QString &oldestPinnedAt);
  void onChannelPinsFailed(const QString &channelId, const QString &message);
  void onChatSearchLoaded(const QString &channelId, const QString &query,
                          int offset, const QVariantList &messages,
                          int totalResults);
  void onChatSearchFailed(const QString &channelId, const QString &message);
  void pumpEmojiQueue();
  void clearMediaCacheState();
  void ackCurrentChannel();
  void onTypingStarted(const QString &channelId, const QString &userId,
                       const QString &displayName);
  void pruneTypers();
  void onCurrentChannelMessagesChanged();
  void onChatMessagesReset(const QString &channelId,
                           const QVariantList &messages);
  void onChatMessagesPrepended(const QString &channelId,
                               const QVariantList &messages);
  void onChatMessagesBatched(const QString &channelId,
                             const QVariantList &messages);
  void onChatMessageAdded(const QString &channelId, const QVariantMap &message);
  void onChatMessageUpdated(const QString &channelId,
                            const QVariantMap &message);
  void onChatMessageDeleted(const QString &channelId, const QString &messageId);
  void onChatAvatarChanged(const QString &userId, const QString &avatarSource);
  // Member roles or guild role colors changed: recolor author names already in the model.
  void onMemberRolesChanged(const QString &guildId);
  void onAttachmentImageCached(const QString &url, const QString &path);
  void onAttachmentImageFailed(const QString &url);

private:
  QString safeCurrentChannelId() const;
  QString buildPendingMessageId() const;
  QVariantMap findCachedMessage(const QString &messageId) const;
  QString filePreviewSource(const QString &filePath) const;
  QString fileContentType(const QString &filePath) const;
  bool isImageFile(const QString &filePath) const;
  QVariantMap pendingAttachmentMap(const QString &filePath) const;
  bool appendPendingAttachment(const QString &filePath);
  void rebuildPendingAttachmentsModel();
  void syncPrimaryPendingAttachment();
  bool isRemoteImageUrl(const QString &url) const;
  QString attachmentImageCachePath(const QString &url) const;
  void ensureAttachmentImageWorker();
  void rebuildChatDataModel();
  void replaceChatDataModel(const QVariantList &messages);
  void syncChatDataModel(const QVariantList &messages);
  int chatDataModelIndexForNonce(const QString &nonce) const;
  void replaceGroupedMessage(const QVariantMap &message);
  QVariantMap prepareMessageForModel(const QVariantMap &message);
  // Replaces the escaped "<#id>" channel tokens left in `html` by DiscordMessage with a
  // highlighted "#name" pill. Names come from the message's own mention_channels, then
  // from the open guild's channels; an unknown channel shows "#unknown".
  QString styleChannelMentions(const QString &html,
                               const QVariantList &mentionChannels) const;
  // Author name color: the author's highest colored role, else the default text color.
  // Asks the client to fetch the member's roles when they are not cached yet.
  QString authorColorFor(const QString &guildId, const QString &authorId);
  // Server nickname if the author has one in this guild, else `baseName`. Asks the gateway
  // for the member when the nickname is not known yet (answer comes via memberNicksChanged()).
  QString authorNameFor(const QString &guildId, const QString &authorId,
                        const QString &baseName);
  int chatDataModelIndexForMessage(const QString &messageId) const;
  bool sameMessageIdentity(const QVariantMap &left,
                           const QVariantMap &right) const;
  void refreshModelGroupingAround(int index);
  void updateAttachmentImageInModel(bb::cascades::ArrayDataModel *model,
                                    const QString &url, const QString &image,
                                    bool loading, bool failed);
  void clearPins();
  void sendSearchRequest(int offset);
  QVariantList usableEmojis(const QString &guildId) const;
  QString expandEmojis(const QString &content) const;
  void prefetchEmojis(const QString &guildId);
  static QString emojiPanelUrl(const QString &id);
  void onEmojiImageFinished(const QString &url, const QString &image);
  void resetHistory();
  void sendHistoryRequest(const QString &cursor);
  void sendPinsRequest(const QString &beforePinnedAt);

  DiscordClient *m_client;
  AppStore *m_store;
  bb::cascades::ArrayDataModel *m_chatDataModel;
  bb::cascades::ArrayDataModel *m_pendingAttachmentsModel;
  bb::cascades::ArrayDataModel *m_pinnedDataModel;
  bb::cascades::ArrayDataModel *m_emojiTabsModel;
  bb::cascades::ArrayDataModel *m_emojiGridModel;
  QString m_emojiGuildId;
  QStringList m_emojiQueue;     // waiting, most recently shown first
  QStringList m_emojiPrefetch;  // the rest of that server's set
  QSet<QString> m_emojiActive;  // being downloaded
  QHash<QString, QString> m_pickedEmojis; // ":name:" -> "<:name:id>"
  bb::cascades::ArrayDataModel *m_searchDataModel;
  bool m_searchLoading;
  bool m_searchHasMore;
  QString m_searchStatus;
  QString m_searchQuery;
  int m_searchOffset; // offset of the last page requested
  bool m_pinsLoading;
  bool m_pinsHasMore;
  QString m_pinsStatus;
  QString m_pinsRequestedBefore; // cursor of the request in flight
  QString m_pinsCursor;          // "pinned_at" of the oldest pin loaded
  // History window kept apart from AppStore, which keeps receiving live messages.
  MessageCache m_history;
  bool m_viewingHistory;
  bool m_historyLoading;
  bool m_historyHasOlder;
  bool m_historyHasNewer;
  QString m_jumpTargetId;
  QThread *m_imageThread;
  AttachmentImageCacheWorker *m_imageWorker;
  QHash<QString, QString> m_cachedAttachmentImages;
  QSet<QString> m_loadingAttachmentImages;
  QString m_currentChannelId;
  QString m_currentGuildId;
  QString m_currentChannelName;
  QStringList m_pendingAttachmentPaths;
  QString m_pendingAttachmentPath;
  QString m_pendingAttachmentName;
  QString m_pendingAttachmentPreview;
  QString m_pendingAttachmentError;
  bool m_pendingAttachmentIsImage;
  qint64 m_lastTypingSentMs;
  QString m_lastTypingChannelId;
  QTimer *m_ackTimer;
  // Typing indicator: user id -> (name, expiry). A TYPING_START lasts ~10 s; it also ends
  // when that user's message arrives.
  struct Typer {
    QString name;
    qint64 untilMs;
  };
  void clearTypers();
  void removeTyper(const QString &userId);
  void rebuildTypingText();
  QString resolveTyperName(const QString &userId, const QString &name) const;
  QMap<QString, Typer> m_typers;
  QStringList m_typerOrder; // oldest first, so the text names people in arrival order
  QTimer *m_typingTimer;
  QString m_typingText;
  QHash<QString, QString> m_lastAckedByChannel;
};

#endif /* ChatController_HPP_ */
