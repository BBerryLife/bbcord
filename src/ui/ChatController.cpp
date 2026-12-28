#include "ChatController.hpp"

#include "../core/AppStore.hpp"
#include "../core/AttachmentImageCacheWorker.hpp"
#include "../core/Client.hpp"
#include "../core/HubIntegration.hpp"
#include "../core/models/Models.hpp"
#include "../utils/EmojiUtils.hpp"
#include "../utils/MarkdownParser.hpp"

#include <QSettings>
#include <QDebug>
#include <bb/system/Clipboard>
#include <bb/system/InvokeManager>
#include <bb/system/InvokeRequest>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QThread>
#include <QUrl>

namespace {
const qint64 kMaxPendingAttachmentBytes = 8 * 1024 * 1024;
const int kMaxPendingAttachments = 10;
const int kAttachmentPreviewWidthPx = 512;
const int kAttachmentPreviewHeightPx = 512;

bool shouldUseDiscordPreview(int originalWidth, int originalHeight) {
  return originalWidth > kAttachmentPreviewWidthPx ||
         originalHeight > kAttachmentPreviewHeightPx;
}

void discordPreviewSize(int originalWidth, int originalHeight,
                        int &previewWidth, int &previewHeight) {
  if (originalWidth <= 0 || originalHeight <= 0) {
    previewWidth = kAttachmentPreviewWidthPx;
    previewHeight = kAttachmentPreviewHeightPx;
    return;
  }

  if (originalWidth <= kAttachmentPreviewWidthPx &&
      originalHeight <= kAttachmentPreviewHeightPx) {
    previewWidth = originalWidth;
    previewHeight = originalHeight;
    return;
  }

  double widthScale = static_cast<double>(kAttachmentPreviewWidthPx) /
                      static_cast<double>(originalWidth);
  double heightScale = static_cast<double>(kAttachmentPreviewHeightPx) /
                       static_cast<double>(originalHeight);
  double scale = widthScale < heightScale ? widthScale : heightScale;
  previewWidth =
      static_cast<int>(static_cast<double>(originalWidth) * scale + 0.5);
  previewHeight =
      static_cast<int>(static_cast<double>(originalHeight) * scale + 0.5);
}

QString discordPreviewUrl(const QString &url, int originalWidth,
                          int originalHeight) {
  QUrl parsed(url.trimmed());
  if (!parsed.isValid()) {
    return url.trimmed();
  }

  QString scheme = parsed.scheme().toLower();
  QString host = parsed.host().toLower();
  if ((scheme != "http" && scheme != "https") ||
      (!host.endsWith("discordapp.com") && !host.endsWith("discordapp.net"))) {
    return url.trimmed();
  }

  parsed.setScheme("https");
  parsed.setHost("media.discordapp.net");

  int previewWidth = kAttachmentPreviewWidthPx;
  int previewHeight = kAttachmentPreviewHeightPx;
  discordPreviewSize(originalWidth, originalHeight, previewWidth,
                     previewHeight);
  parsed.removeAllQueryItems("width");
  parsed.removeAllQueryItems("height");
  parsed.removeAllQueryItems("format");
  parsed.addQueryItem("width", QString::number(previewWidth));
  parsed.addQueryItem("height", QString::number(previewHeight));
  // media.discordapp.net returns WebP by default, which ImageView cannot decode
  // (the file is cached with a .png extension), so request format=png explicitly.
  parsed.addQueryItem("format", "png");

  // Gateway attachment URLs end with "&" ("...&hm=<hash>&"), which produced
  // "...&&width=512"; collapse runs of "&".
  QString result = parsed.toString();
  while (result.contains("&&")) {
    result.replace("&&", "&");
  }
  return result;
}
} // namespace

ChatController::ChatController(DiscordClient *client, AppStore *store,
                               QObject *parent)
    : QObject(parent), m_client(client), m_store(store),
      m_chatDataModel(new bb::cascades::ArrayDataModel(this)),
      m_pendingAttachmentsModel(new bb::cascades::ArrayDataModel(this)),
      m_pinnedDataModel(new bb::cascades::ArrayDataModel(this)),
      m_emojiTabsModel(new bb::cascades::ArrayDataModel(this)),
      m_emojiGridModel(new bb::cascades::ArrayDataModel(this)),
      m_pinsLoading(false), m_pinsHasMore(false),
      m_searchDataModel(new bb::cascades::ArrayDataModel(this)),
      m_searchLoading(false), m_searchHasMore(false), m_searchOffset(0),
      m_viewingHistory(false),
      m_historyLoading(false), m_historyHasOlder(false),
      m_historyHasNewer(false),
      m_imageThread(0), m_imageWorker(0), m_pendingAttachmentIsImage(false),
      m_lastTypingSentMs(0), m_ackTimer(0), m_typingTimer(0) {
  if (m_client) {
    connect(this, SIGNAL(initialMessagesRequested(QString, QString)), m_client,
            SLOT(loadInitialChatMessages(QString, QString)));
    connect(this, SIGNAL(olderMessagesRequested(QString, QString)), m_client,
            SLOT(loadOlderChatMessages(QString, QString)));
    connect(
        this,
        SIGNAL(sendMessageRequested(QString, QString, QString, QString,
                                    QStringList)),
        m_client,
        SLOT(sendChatMessage(QString, QString, QString, QString, QStringList)));
    connect(this, SIGNAL(pinsRequested(QString, QString)), m_client,
            SLOT(loadChatPins(QString, QString)));
    connect(m_client,
            SIGNAL(channelPinsLoaded(QString, QString, QVariantList, bool,
                                     QString)),
            this,
            SLOT(onChannelPinsLoaded(QString, QString, QVariantList, bool,
                                     QString)));
    connect(m_client, SIGNAL(channelPinsFailed(QString, QString)), this,
            SLOT(onChannelPinsFailed(QString, QString)));
    connect(this, SIGNAL(searchRequested(QString, QString, QString, int)),
            m_client,
            SLOT(searchChatMessages(QString, QString, QString, int)));
    connect(m_client,
            SIGNAL(chatSearchLoaded(QString, QString, int, QVariantList, int)),
            this,
            SLOT(onChatSearchLoaded(QString, QString, int, QVariantList, int)));
    connect(m_client, SIGNAL(chatSearchFailed(QString, QString)), this,
            SLOT(onChatSearchFailed(QString, QString)));
    connect(this, SIGNAL(historyRequested(QString, QString)), m_client,
            SLOT(loadChannelHistory(QString, QString)));
    connect(m_client,
            SIGNAL(channelHistoryLoaded(QString, QString, QVariantList)), this,
            SLOT(onChannelHistoryLoaded(QString, QString, QVariantList)));
    connect(m_client, SIGNAL(channelHistoryFailed(QString, QString)), this,
            SLOT(onChannelHistoryFailed(QString, QString)));
    connect(this, SIGNAL(typingRequested(QString)), m_client,
            SLOT(sendChatTyping(QString)));
    connect(this, SIGNAL(ackRequested(QString, QString)), m_client,
            SLOT(ackChatMessage(QString, QString)));
    connect(m_client, SIGNAL(typingStarted(QString, QString, QString)), this,
            SLOT(onTypingStarted(QString, QString, QString)));
    connect(this, SIGNAL(editMessageRequested(QString, QString, QString)),
            m_client, SLOT(editChatMessage(QString, QString, QString)));
    connect(this, SIGNAL(deleteMessageRequested(QString, QString)), m_client,
            SLOT(deleteChatMessage(QString, QString)));
  }

  if (m_store) {
    connect(m_store, SIGNAL(currentChannelMessagesChanged()), this,
            SLOT(onCurrentChannelMessagesChanged()));
    connect(m_store, SIGNAL(chatMessagesReset(QString, QVariantList)), this,
            SLOT(onChatMessagesReset(QString, QVariantList)));
    connect(m_store, SIGNAL(chatMessagesPrepended(QString, QVariantList)), this,
            SLOT(onChatMessagesPrepended(QString, QVariantList)));
    connect(m_store, SIGNAL(chatMessagesBatched(QString, QVariantList)), this,
            SLOT(onChatMessagesBatched(QString, QVariantList)));
    connect(m_store, SIGNAL(chatMessageAdded(QString, QVariantMap)), this,
            SLOT(onChatMessageAdded(QString, QVariantMap)));
    connect(m_store, SIGNAL(chatMessageUpdated(QString, QVariantMap)), this,
            SLOT(onChatMessageUpdated(QString, QVariantMap)));
    connect(m_store, SIGNAL(chatMessageDeleted(QString, QString)), this,
            SLOT(onChatMessageDeleted(QString, QString)));
    connect(m_store, SIGNAL(chatAvatarChanged(QString, QString)), this,
            SLOT(onChatAvatarChanged(QString, QString)));
    connect(m_store, SIGNAL(memberRolesChanged(QString)), this,
            SLOT(onMemberRolesChanged(QString)));
    connect(m_store, SIGNAL(guildRolesChanged(QString)), this,
            SLOT(onMemberRolesChanged(QString)));
    // Nicknames change displayed names; same refresh pass as role colors.
    connect(m_store, SIGNAL(memberNicksChanged(QString)), this,
            SLOT(onMemberRolesChanged(QString)));
  }
}

ChatController::~ChatController() {
  if (m_imageWorker != 0) {
    QMetaObject::invokeMethod(m_imageWorker, "cancelAll",
                              Qt::BlockingQueuedConnection);
  }

  if (m_imageThread != 0) {
    m_imageThread->quit();
    m_imageThread->wait(2000);
  }
}

QString ChatController::currentChannelId() const { return m_currentChannelId; }

QString ChatController::currentGuildId() const { return m_currentGuildId; }

QString ChatController::currentChannelName() const {
  return m_currentChannelName;
}

bool ChatController::hasPendingAttachment() const {
  return !m_pendingAttachmentPaths.isEmpty();
}

QString ChatController::pendingAttachmentName() const {
  return m_pendingAttachmentName;
}

QString ChatController::pendingAttachmentPreview() const {
  return m_pendingAttachmentPreview;
}

bool ChatController::pendingAttachmentIsImage() const {
  return m_pendingAttachmentIsImage;
}

QString ChatController::pendingAttachmentError() const {
  return m_pendingAttachmentError;
}

bb::cascades::DataModel *ChatController::pendingAttachmentsModel() const {
  return m_pendingAttachmentsModel;
}

bb::cascades::DataModel *ChatController::chatDataModel() const {
  return m_chatDataModel;
}

void ChatController::openChannel(const QString &channelId,
                                 const QString &guildId,
                                 const QString &channelName) {
  QString safeChannelId = channelId.trimmed();
  if (safeChannelId.isEmpty()) {
    return;
  }

  bool changed = m_currentChannelId != safeChannelId ||
                 m_currentGuildId != guildId.trimmed() ||
                 m_currentChannelName != channelName;

  m_currentChannelId = safeChannelId;
  m_currentGuildId = guildId.trimmed();
  m_currentChannelName = channelName;

  if (m_client) {
    m_client->subscribeToGuildChannel(safeChannelId, m_currentGuildId);
    m_client->selectChannel(safeChannelId);
  } else if (m_store) {
    m_store->selectChannel(safeChannelId);
  }

  if (changed) {
    clearTypers();
    clearPins();
    clearSearch();
    resetHistory();
    rebuildChatDataModel();
    emit currentChannelChanged();
  }

  requestInitialMessages();
}

void ChatController::closeChannel() {
  if (m_currentChannelId.isEmpty() && m_currentGuildId.isEmpty() &&
      m_currentChannelName.isEmpty()) {
    return;
  }

  m_currentChannelId.clear();
  m_currentGuildId.clear();
  m_currentChannelName.clear();
  clearTypers();
  clearPins();
  resetHistory();
  m_chatDataModel->clear();
  // Also tell AppStore the channel was left: its selectedChannelId() drives the
  // "is the user looking at this channel" checks (badge recompute, GatewayHandler),
  // so a stale value hid unread marks for messages arriving after closing.
  if (m_store) {
    m_store->clearChannelSelection();
  }
  emit chatDataModelChanged();
  emit currentChannelChanged();
}

bb::cascades::DataModel *ChatController::pinnedDataModel() const {
  return m_pinnedDataModel;
}

void ChatController::clearPins() {
  m_pinnedDataModel->clear();
  m_pinsLoading = false;
  m_pinsHasMore = false;
  m_pinsStatus.clear();
  m_pinsRequestedBefore.clear();
  m_pinsCursor.clear();
  emit pinsStateChanged();
}

void ChatController::requestPins() {
  if (m_currentChannelId.isEmpty() || m_pinsLoading) {
    return;
  }
  clearPins();
  sendPinsRequest(QString());
}

void ChatController::requestMorePins() {
  if (m_pinsLoading || !m_pinsHasMore || m_pinsCursor.isEmpty()) {
    return;
  }
  sendPinsRequest(m_pinsCursor);
}

void ChatController::sendPinsRequest(const QString &beforePinnedAt) {
  m_pinsLoading = true;
  m_pinsStatus.clear();
  m_pinsRequestedBefore = beforePinnedAt;
  emit pinsStateChanged();
  emit pinsRequested(m_currentChannelId, beforePinnedAt);
}

void ChatController::onChannelPinsLoaded(const QString &channelId,
                                         const QString &beforePinnedAt,
                                         const QVariantList &messages,
                                         bool hasMore,
                                         const QString &oldestPinnedAt) {
  // A late answer for a channel that was left, or for a page no longer wanted.
  if (!m_pinsLoading || channelId != m_currentChannelId ||
      beforePinnedAt != m_pinsRequestedBefore) {
    return;
  }

  for (int i = 0; i < messages.size(); ++i) {
    m_pinnedDataModel->append(
        prepareMessageForModel(messages.at(i).toMap()));
  }
  m_pinsLoading = false;
  m_pinsHasMore = hasMore;
  m_pinsCursor = oldestPinnedAt;
  m_pinsStatus = m_pinnedDataModel->size() == 0
                     ? tr("This channel has no pinned messages.")
                     : QString();
  emit pinsStateChanged();
}

void ChatController::onChannelPinsFailed(const QString &channelId,
                                         const QString &message) {
  if (!m_pinsLoading || channelId != m_currentChannelId) {
    return;
  }
  m_pinsLoading = false;
  m_pinsStatus = message;
  emit pinsStateChanged();
}

bb::cascades::DataModel *ChatController::searchDataModel() const {
  return m_searchDataModel;
}

void ChatController::clearSearch() {
  m_searchDataModel->clear();
  m_searchLoading = false;
  m_searchHasMore = false;
  m_searchStatus.clear();
  m_searchQuery.clear();
  m_searchOffset = 0;
  emit searchStateChanged();
}

void ChatController::searchMessages(const QString &query) {
  QString trimmed = query.trimmed();
  if (m_currentChannelId.isEmpty() || trimmed.isEmpty()) {
    return;
  }
  clearSearch();
  m_searchQuery = trimmed;
  sendSearchRequest(0);
}

void ChatController::requestMoreSearchResults() {
  if (m_searchLoading || !m_searchHasMore || m_searchQuery.isEmpty()) {
    return;
  }
  sendSearchRequest(m_searchOffset + 25);
}

void ChatController::sendSearchRequest(int offset) {
  m_searchOffset = offset;
  m_searchLoading = true;
  m_searchStatus.clear();
  emit searchStateChanged();
  emit searchRequested(m_currentGuildId, m_currentChannelId, m_searchQuery,
                       offset);
}

void ChatController::onChatSearchLoaded(const QString &channelId,
                                        const QString &query, int offset,
                                        const QVariantList &messages,
                                        int totalResults) {
  // A late answer for another channel, query or page.
  if (!m_searchLoading || channelId != m_currentChannelId ||
      query != m_searchQuery || offset != m_searchOffset) {
    return;
  }
  for (int i = 0; i < messages.size(); ++i) {
    m_searchDataModel->append(
        prepareMessageForModel(messages.at(i).toMap()));
  }
  m_searchLoading = false;
  // Discord refuses offsets above 9975.
  m_searchHasMore = offset + 25 < totalResults && offset + 25 <= 9975;
  m_searchStatus = m_searchDataModel->size() == 0
                       ? tr("No messages found.")
                       : tr("%1 results").arg(totalResults);
  emit searchStateChanged();
}

void ChatController::onChatSearchFailed(const QString &channelId,
                                        const QString &message) {
  if (!m_searchLoading || channelId != m_currentChannelId) {
    return;
  }
  m_searchLoading = false;
  m_searchStatus = message;
  emit searchStateChanged();
}

bb::cascades::DataModel *ChatController::emojiTabsModel() const {
  return m_emojiTabsModel;
}

bb::cascades::DataModel *ChatController::emojiGridModel() const {
  return m_emojiGridModel;
}

// Every server's emoji are listed. Discord's rules decide which can be sent: without
// Nitro only the current server's still emoji, the rest come back with "locked" set.
// Role-locked emoji are left out without one of the roles.
QVariantList ChatController::usableEmojis(const QString &guildId) const {
  QVariantList usable;
  if (!m_client || !m_store || guildId.isEmpty()) {
    return usable;
  }
  bool nitro = m_client->premiumType() > 0;
  QStringList myRoles = m_store->currentUserRoleIdsForGuild(guildId);
  QVariantList all = m_client->guildEmojis().value(guildId).toList();
  for (int i = 0; i < all.size(); ++i) {
    QVariantMap emoji = all.at(i).toMap();
    emoji["locked"] = !nitro && (guildId != m_currentGuildId ||
                                 emoji.value("animated").toBool());
    QStringList roles = emoji.value("roles").toStringList();
    bool allowed = roles.isEmpty();
    for (int j = 0; !allowed && j < roles.size(); ++j) {
      allowed = myRoles.contains(roles.at(j));
    }
    if (allowed) {
      usable.append(emoji);
    }
  }
  return usable;
}

void ChatController::prepareEmojiPanel() {
  m_emojiTabsModel->clear();
  if (!m_store) {
    return;
  }
  QVariantMap systemTab;
  systemTab["guildId"] = QString();
  systemTab["icon"] = QString("asset:///images/emoji/1f600.png");
  systemTab["label"] = QString::fromUtf8("\xf0\x9f\x98\x80");
  m_emojiTabsModel->append(systemTab);

  // Server list order, with the current server first.
  QVariantList guilds = m_store->guilds();
  bool currentStillUsable = m_emojiGuildId.isEmpty();
  int insertCurrentAt = 1;
  for (int i = 0; i < guilds.size(); ++i) {
    QVariantMap guild = guilds.at(i).toMap();
    QString guildId = guild.value("id").toString();
    if (usableEmojis(guildId).isEmpty()) {
      continue;
    }
    QVariantMap tab;
    tab["guildId"] = guildId;
    tab["icon"] = guild.value("icon").toString();
    tab["label"] = guild.value("initials").toString();
    if (guildId == m_currentGuildId) {
      m_emojiTabsModel->insert(insertCurrentAt, tab);
    } else {
      m_emojiTabsModel->append(tab);
    }
    if (guildId == m_emojiGuildId) {
      currentStillUsable = true;
    }
  }
  selectEmojiGuild(currentStillUsable ? m_emojiGuildId : QString());
  // Fetch this server's emoji while the built-in tab is still on screen.
  if (m_emojiGuildId.isEmpty()) {
    prefetchEmojis(m_currentGuildId);
  }
}

void ChatController::prefetchEmojis(const QString &guildId) {
  m_emojiPrefetch.clear();
  QVariantList emojis = usableEmojis(guildId);
  for (int i = 0; i < emojis.size(); ++i) {
    QString url = emojiPanelUrl(emojis.at(i).toMap().value("id").toString());
    if (cachedImageSource(url).isEmpty()) {
      m_emojiPrefetch.append(url);
    }
  }
  pumpEmojiQueue();
}

// Always the small still PNG, also for animated ones: cheap to load and draw.
QString ChatController::emojiPanelUrl(const QString &id) {
  return QString("https://cdn.discordapp.com/emojis/%1.png?size=48").arg(id);
}

void ChatController::selectEmojiGuild(const QString &guildId) {
  m_emojiGuildId = guildId;
  m_emojiQueue.clear();
  m_emojiGridModel->clear();

  QVariantList emojis = usableEmojis(guildId);
  QVariantList items;
  for (int i = 0; i < emojis.size(); ++i) {
    QVariantMap emoji = emojis.at(i).toMap();
    QString url = emojiPanelUrl(emoji.value("id").toString());
    emoji["url"] = url;
    emoji["image"] = cachedImageSource(url);
    items.append(emoji);
  }
  m_emojiGridModel->append(items);

  for (int i = 0; i < m_emojiTabsModel->size(); ++i) {
    QVariantMap tab = m_emojiTabsModel->value(i).toMap();
    bool selected = tab.value("guildId").toString() == guildId;
    if (!tab.contains("selected") || tab.value("selected").toBool() != selected) {
      tab["selected"] = selected;
      m_emojiTabsModel->replace(i, tab);
    }
  }

  if (!guildId.isEmpty()) {
    prefetchEmojis(guildId);
  }
}

void ChatController::loadEmojiImage(const QString &url) {
  if (url.isEmpty() || m_emojiActive.contains(url)) {
    return;
  }
  m_emojiQueue.removeAll(url);
  m_emojiQueue.prepend(url);
  // Cells scrolled far past are dropped; they ask again when shown.
  while (m_emojiQueue.size() > 64) {
    m_emojiQueue.removeLast();
  }
  pumpEmojiQueue();
}

void ChatController::pumpEmojiQueue() {
  // Cells on screen first, then the rest of the server's set.
  while (m_emojiActive.size() < 6 &&
         (!m_emojiQueue.isEmpty() || !m_emojiPrefetch.isEmpty())) {
    QString url = !m_emojiQueue.isEmpty() ? m_emojiQueue.takeFirst()
                                          : m_emojiPrefetch.takeFirst();
    if (m_emojiActive.contains(url)) {
      continue;
    }
    QString source = cachedImageSource(url);
    if (!source.isEmpty()) {
      onEmojiImageFinished(url, source);
      continue;
    }
    m_emojiActive.insert(url);
    requestCachedImage(url);
  }
}

void ChatController::onEmojiImageFinished(const QString &url,
                                          const QString &image) {
  if (!url.startsWith("https://cdn.discordapp.com/emojis/") ||
      !url.endsWith("?size=48")) {
    return;
  }
  m_emojiActive.remove(url);
  if (!image.isEmpty()) {
    for (int i = 0; i < m_emojiGridModel->size(); ++i) {
      QVariantMap item = m_emojiGridModel->value(i).toMap();
      if (item.value("url").toString() == url) {
        if (item.value("image").toString() != image) {
          item["image"] = image;
          m_emojiGridModel->replace(i, item);
        }
        break;
      }
    }
  }
  QMetaObject::invokeMethod(this, "pumpEmojiQueue", Qt::QueuedConnection);
}

QString ChatController::useCustomEmoji(const QString &id, const QString &name,
                                       bool animated) {
  QString token = QString(animated ? "<a:%1:%2>" : "<:%1:%2>").arg(name, id);
  QString alias = QString(":%1:").arg(name);
  // Two servers can use one name for different emoji.
  for (int n = 2; m_pickedEmojis.contains(alias) &&
                  m_pickedEmojis.value(alias) != token;
       ++n) {
    alias = QString(":%1~%2:").arg(name).arg(n);
  }
  m_pickedEmojis.insert(alias, token);
  return alias;
}

QString ChatController::expandEmojis(const QString &content) const {
  QString result = content;
  QHash<QString, QString>::const_iterator it = m_pickedEmojis.constBegin();
  for (; it != m_pickedEmojis.constEnd(); ++it) {
    int pos = 0;
    while ((pos = result.indexOf(it.key(), pos)) >= 0) {
      // Leave a ":name:" that is already part of a "<:name:id>" token alone.
      bool inToken =
          (pos >= 1 && result.at(pos - 1) == '<') ||
          (pos >= 2 && result.at(pos - 1) == 'a' && result.at(pos - 2) == '<');
      if (inToken) {
        pos += it.key().size();
        continue;
      }
      result.replace(pos, it.key().size(), it.value());
      pos += it.value().size();
    }
  }
  return result;
}

void ChatController::resetHistory() {
  bool wasViewing = m_viewingHistory;
  m_history.clear();
  m_viewingHistory = false;
  m_historyLoading = false;
  m_historyHasOlder = false;
  m_historyHasNewer = false;
  m_jumpTargetId.clear();
  if (wasViewing) {
    emit historyChanged();
  }
}

void ChatController::sendHistoryRequest(const QString &cursor) {
  m_historyLoading = true;
  emit historyChanged();
  emit historyRequested(m_currentChannelId, cursor);
}

void ChatController::jumpToMessage(const QString &messageId) {
  if (m_currentChannelId.isEmpty() || messageId.isEmpty()) {
    return;
  }
  if (indexForMessage(messageId) >= 0) {
    emit messageJumpReady(messageId);
    return;
  }
  if (m_historyLoading) {
    return;
  }
  m_jumpTargetId = messageId;
  sendHistoryRequest("around:" + messageId);
}

void ChatController::returnToLatest() {
  if (!m_viewingHistory) {
    return;
  }
  resetHistory();
  rebuildChatDataModel();
  emit historyChanged();
  scheduleAck();
}

void ChatController::requestNewerMessages() {
  if (!m_viewingHistory || m_historyLoading || !m_historyHasNewer) {
    return;
  }
  QString newest = m_history.newestMessageId(m_currentChannelId);
  if (!newest.isEmpty()) {
    sendHistoryRequest("after:" + newest);
  }
}

void ChatController::onChannelHistoryLoaded(const QString &channelId,
                                            const QString &cursor,
                                            const QVariantList &messages) {
  if (!m_historyLoading || channelId != m_currentChannelId) {
    return;
  }
  m_historyLoading = false;

  QList<DiscordMessage> parsed;
  for (int i = 0; i < messages.size(); ++i) {
    DiscordMessage message =
        DiscordMessage::fromVariantMap(messages.at(i).toMap());
    if (!message.id.isEmpty()) {
      message.guildId = m_currentGuildId;
      parsed.append(message);
    }
  }
  QString mode = cursor.section(':', 0, 0);

  if (mode == "around") {
    m_history.clear();
    m_history.setInitialMessages(channelId, m_currentGuildId, parsed, true);
    m_viewingHistory = true;
    m_historyHasOlder = true;
    m_historyHasNewer = true;
    emit historyChanged();
    syncChatDataModel(currentMessages());
    if (indexForMessage(m_jumpTargetId) >= 0) {
      emit messageJumpReady(m_jumpTargetId);
    }
  } else if (mode == "before" && m_viewingHistory) {
    QVariantList added = m_history.prependOlderMessages(channelId, parsed,
                                                        parsed.size() >= 50);
    m_historyHasOlder = parsed.size() >= 50;
    QVariantList current = currentMessages();
    for (int i = 0; i < added.size(); ++i) {
      m_chatDataModel->insert(i, prepareMessageForModel(added.at(i).toMap()));
    }
    // The window is capped: drop the newest rows the cache trimmed.
    while (m_chatDataModel->size() > current.size()) {
      m_chatDataModel->removeAt(m_chatDataModel->size() - 1);
      m_historyHasNewer = true;
    }
    if (added.size() < current.size()) {
      // Grouping of the old first row may have changed.
      m_chatDataModel->replace(
          added.size(),
          prepareMessageForModel(current.at(added.size()).toMap()));
    }
  } else if (mode == "after" && m_viewingHistory) {
    if (parsed.size() < 50) {
      // Caught up with the present.
      returnToLatest();
      return;
    }
    m_history.addOrReplaceMessages(parsed);
    QVariantList current = currentMessages();
    for (int i = 0; i < current.size(); ++i) {
      QVariantMap message = current.at(i).toMap();
      if (chatDataModelIndexForMessage(message.value("id").toString()) < 0) {
        m_chatDataModel->append(prepareMessageForModel(message));
      }
    }
    while (m_chatDataModel->size() > current.size()) {
      m_chatDataModel->removeAt(0);
      m_historyHasOlder = true;
    }
  }
  emit historyChanged();
}

void ChatController::onChannelHistoryFailed(const QString &channelId,
                                            const QString &message) {
  Q_UNUSED(message);
  if (channelId == m_currentChannelId) {
    m_historyLoading = false;
    emit historyChanged();
  }
}

bool ChatController::channelNotificationsEnabled(
    const QString &channelId) const {
  QSettings settings;
  return !settings.value("notify/off/" + channelId, false).toBool();
}

void ChatController::setChannelNotificationsEnabled(const QString &channelId,
                                                    bool enabled) {
  if (channelId.isEmpty()) {
    return;
  }
  QSettings settings;
  if (enabled) {
    settings.remove("notify/off/" + channelId);
  } else {
    settings.setValue("notify/off/" + channelId, true);
  }
  settings.sync();
}

void ChatController::markThreadChannel(const QString &channelId) {
  if (m_client) {
    m_client->markThreadChannel(channelId);
  }
}

QVariantList ChatController::currentMessages() const {
  if (m_viewingHistory) {
    return m_history.messagesForChannel(safeCurrentChannelId());
  }
  return m_store ? m_store->messagesForChannel(safeCurrentChannelId())
                 : QVariantList();
}

QVariantList
ChatController::messagesForChannel(const QString &channelId) const {
  return m_store ? m_store->messagesForChannel(channelId) : QVariantList();
}

bool ChatController::isInitialLoaded() const {
  return m_store && m_store->isChatInitialLoaded(safeCurrentChannelId());
}

bool ChatController::needsEmptyDmWarning() const {
  if (m_store == 0 || m_currentChannelId.isEmpty() ||
      !m_currentGuildId.isEmpty()) {
    return false;
  }
  // Only once the history is loaded: an empty list while still loading is not "no history".
  // Pending (just sent) messages count as messages, so only the first send warns.
  return isInitialLoaded() && currentMessages().isEmpty();
}

bool ChatController::isLoadingInitial() const {
  return m_store && m_store->isChatLoadingInitial(safeCurrentChannelId());
}

bool ChatController::isLoadingBefore() const {
  if (m_viewingHistory) {
    return m_historyLoading;
  }
  return m_store && m_store->isChatLoadingBefore(safeCurrentChannelId());
}

bool ChatController::hasMoreBefore() const {
  if (m_viewingHistory) {
    return m_historyHasOlder;
  }
  return m_store && m_store->hasMoreChatBefore(safeCurrentChannelId());
}

QString ChatController::oldestMessageId() const {
  return m_store ? m_store->oldestChatMessageId(safeCurrentChannelId())
                 : QString();
}

QString ChatController::newestMessageId() const {
  return m_store ? m_store->newestChatMessageId(safeCurrentChannelId())
                 : QString();
}

int ChatController::indexForMessage(const QString &messageId) const {
  return chatDataModelIndexForMessage(messageId);
}

void ChatController::requestInitialMessages() {
  QString channelId = safeCurrentChannelId();
  if (channelId.isEmpty() || !m_store) {
    return;
  }

  if (m_store->isChatInitialLoaded(channelId) ||
      m_store->isChatLoadingInitial(channelId)) {
    return;
  }

  m_store->setChatLoadingInitial(channelId, true);
  emit initialMessagesRequested(channelId, m_currentGuildId);
}

void ChatController::requestOlderMessages() {
  QString channelId = safeCurrentChannelId();
  if (channelId.isEmpty() || !m_store) {
    return;
  }

  if (m_viewingHistory) {
    QString oldest = m_history.oldestMessageId(channelId);
    if (!m_historyLoading && m_historyHasOlder && !oldest.isEmpty()) {
      sendHistoryRequest("before:" + oldest);
    }
    return;
  }

  if (!m_store->isChatInitialLoaded(channelId) ||
      m_store->isChatLoadingBefore(channelId) ||
      !m_store->hasMoreChatBefore(channelId)) {
    return;
  }

  QString beforeMessageId = m_store->oldestChatMessageId(channelId);
  if (beforeMessageId.isEmpty()) {
    return;
  }

  m_store->setChatLoadingBefore(channelId, true);
  emit olderMessagesRequested(channelId, beforeMessageId);
}

bool ChatController::setPendingAttachment(const QString &filePath) {
  m_pendingAttachmentPaths.clear();
  bool added = appendPendingAttachment(filePath);
  syncPrimaryPendingAttachment();
  rebuildPendingAttachmentsModel();
  emit pendingAttachmentChanged();
  return added;
}

int ChatController::addPendingAttachments(const QVariantList &filePaths) {
  int added = 0;
  for (int i = 0; i < filePaths.size(); ++i) {
    if (m_pendingAttachmentPaths.size() >= kMaxPendingAttachments) {
      m_pendingAttachmentError = tr("Maximum 10 attachments");
      break;
    }
    if (appendPendingAttachment(filePaths.at(i).toString())) {
      ++added;
    }
  }

  syncPrimaryPendingAttachment();
  rebuildPendingAttachmentsModel();
  emit pendingAttachmentChanged();
  return added;
}

void ChatController::removePendingAttachment(int index) {
  if (index < 0 || index >= m_pendingAttachmentPaths.size()) {
    return;
  }

  m_pendingAttachmentPaths.removeAt(index);
  m_pendingAttachmentError.clear();
  syncPrimaryPendingAttachment();
  rebuildPendingAttachmentsModel();
  emit pendingAttachmentChanged();
}

void ChatController::clearPendingAttachment() {
  if (m_pendingAttachmentPaths.isEmpty() && m_pendingAttachmentPath.isEmpty() &&
      m_pendingAttachmentName.isEmpty() &&
      m_pendingAttachmentPreview.isEmpty() &&
      m_pendingAttachmentError.isEmpty() && !m_pendingAttachmentIsImage) {
    return;
  }

  m_pendingAttachmentPaths.clear();
  m_pendingAttachmentPath.clear();
  m_pendingAttachmentName.clear();
  m_pendingAttachmentPreview.clear();
  m_pendingAttachmentError.clear();
  m_pendingAttachmentIsImage = false;
  rebuildPendingAttachmentsModel();
  emit pendingAttachmentChanged();
}

QString ChatController::sendMessage(const QString &content,
                                    const QString &replyMessageId,
                                    const QString &replyAuthor,
                                    const QString &replyMessage) {
  QString channelId = safeCurrentChannelId();
  QString trimmedContent = expandEmojis(content.trimmed());
  QStringList attachmentPaths = m_pendingAttachmentPaths;
  bool hasAttachment = !attachmentPaths.isEmpty();
  if (channelId.isEmpty() || (!hasAttachment && trimmedContent.isEmpty()) ||
      !m_store) {
    return QString();
  }

  returnToLatest();

  QString pendingId = buildPendingMessageId();
  DiscordMessage message;
  message.id = pendingId;
  message.channelId = channelId;
  message.guildId = m_currentGuildId;
  message.nonce = pendingId;
  message.content = trimmedContent;
  message.timestamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
  message.replyMessageId = replyMessageId.trimmed();
  message.replyAuthor = replyAuthor;
  message.replyContent = replyMessage;
  message.author.id = m_store->currentUserId();
  message.author.username = m_store->currentUserName();
  message.author.globalName = m_store->currentUserName();

  for (int i = 0; i < attachmentPaths.size(); ++i) {
    DiscordAttachment attachment;
    QFileInfo fileInfo(attachmentPaths.at(i));
    attachment.id = QString::number(i);
    attachment.filename = fileInfo.fileName();
    attachment.url = filePreviewSource(attachmentPaths.at(i));
    attachment.proxyUrl = attachment.url;
    attachment.contentType = fileContentType(attachmentPaths.at(i));
    attachment.size = static_cast<int>(fileInfo.size());
    if (attachment.isImage()) {
      attachment.width = 24;
      attachment.height = 18;
    }
    message.attachments.append(attachment);
  }

  m_store->addPendingChatMessage(message);
  emit sendMessageRequested(channelId, trimmedContent, pendingId,
                            message.replyMessageId, attachmentPaths);
  clearPendingAttachment();
  return pendingId;
}

void ChatController::notifyTyping() {
  // The official client re-sends the typing event about every 8-10 s while the user
  // keeps typing; a Discord typing indicator lasts ~10 s.
  const qint64 kTypingIntervalMs = 8000;
  QString channelId = safeCurrentChannelId();
  if (channelId.isEmpty() || !m_store) {
    return;
  }

  qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
  if (channelId == m_lastTypingChannelId && m_lastTypingSentMs != 0 &&
      nowMs - m_lastTypingSentMs < kTypingIntervalMs) {
    return;
  }

  m_lastTypingSentMs = nowMs;
  m_lastTypingChannelId = channelId;
  emit typingRequested(channelId);
}

void ChatController::onTypingStarted(const QString &channelId,
                                     const QString &userId,
                                     const QString &displayName) {
  if (!m_store || channelId != safeCurrentChannelId() || userId.isEmpty() ||
      userId == m_store->currentUserId()) {
    return;
  }

  if (!m_typers.contains(userId)) {
    m_typerOrder.append(userId);
  }
  Typer typer;
  // Typing events repeat every few seconds: keep the name already resolved for this person
  // instead of searching the chat again.
  typer.name = (displayName.isEmpty() && m_typers.contains(userId))
                   ? m_typers.value(userId).name
                   : resolveTyperName(userId, displayName);
  typer.untilMs = QDateTime::currentMSecsSinceEpoch() + 10000;
  m_typers.insert(userId, typer);

  if (m_typingTimer == 0) {
    m_typingTimer = new QTimer(this);
    m_typingTimer->setInterval(1000);
    connect(m_typingTimer, SIGNAL(timeout()), this, SLOT(pruneTypers()));
  }
  if (!m_typingTimer->isActive()) {
    m_typingTimer->start();
  }
  rebuildTypingText();
}

QString ChatController::resolveTyperName(const QString &userId,
                                         const QString &name) const {
  if (!name.isEmpty()) {
    return name;
  }
  // DMs: the gateway sends no member. Use the name this person already has in the chat.
  QVariantList messages = currentMessages();
  for (int i = messages.size() - 1; i >= 0; --i) {
    QVariantMap message = messages.at(i).toMap();
    if (message.value("authorId").toString() == userId) {
      QString author = message.value("author").toString().trimmed();
      if (!author.isEmpty()) {
        return author;
      }
    }
  }
  // One-to-one DM that has no message from them yet: the chat title is their name. A group
  // DM title lists several names, so do not guess there.
  if (m_currentGuildId.isEmpty() && !m_currentChannelName.isEmpty() &&
      !m_currentChannelName.contains(',')) {
    return m_currentChannelName;
  }
  return tr("Someone");
}

void ChatController::pruneTypers() {
  qint64 now = QDateTime::currentMSecsSinceEpoch();
  QStringList expired;
  for (int i = 0; i < m_typerOrder.size(); ++i) {
    const QString &userId = m_typerOrder.at(i);
    if (m_typers.value(userId).untilMs <= now) {
      expired.append(userId);
    }
  }
  for (int i = 0; i < expired.size(); ++i) {
    m_typers.remove(expired.at(i));
    m_typerOrder.removeAll(expired.at(i));
  }
  if (m_typers.isEmpty() && m_typingTimer != 0) {
    m_typingTimer->stop();
  }
  if (!expired.isEmpty()) {
    rebuildTypingText();
  }
}

void ChatController::removeTyper(const QString &userId) {
  if (userId.isEmpty() || !m_typers.contains(userId)) {
    return;
  }
  m_typers.remove(userId);
  m_typerOrder.removeAll(userId);
  if (m_typers.isEmpty() && m_typingTimer != 0) {
    m_typingTimer->stop();
  }
  rebuildTypingText();
}

void ChatController::clearTypers() {
  if (m_typingTimer != 0) {
    m_typingTimer->stop();
  }
  m_typers.clear();
  m_typerOrder.clear();
  rebuildTypingText();
}

void ChatController::rebuildTypingText() {
  QStringList names;
  for (int i = 0; i < m_typerOrder.size(); ++i) {
    names.append(m_typers.value(m_typerOrder.at(i)).name);
  }

  QString text;
  if (names.size() == 1) {
    text = tr("%1 is typing...").arg(names.at(0));
  } else if (names.size() == 2) {
    text = tr("%1 and %2 are typing...").arg(names.at(0)).arg(names.at(1));
  } else if (names.size() == 3) {
    text = tr("%1, %2, and %3 are typing...")
               .arg(names.at(0))
               .arg(names.at(1))
               .arg(names.at(2));
  } else if (names.size() > 3) {
    text = tr("Several people are typing...");
  }

  if (text != m_typingText) {
    m_typingText = text;
    emit typingTextChanged();
  }
}

void ChatController::scheduleAck() {
  if (m_ackTimer == 0) {
    m_ackTimer = new QTimer(this);
    m_ackTimer->setSingleShot(true);
    connect(m_ackTimer, SIGNAL(timeout()), this, SLOT(ackCurrentChannel()));
  }
  // Debounce: a burst of messages (or the initial load) produces one ack.
  m_ackTimer->start(1500);
}

void ChatController::ackCurrentChannel() {
  if (!m_store || m_viewingHistory || !HubIntegration::isUiForeground()) {
    return;
  }
  QString channelId = safeCurrentChannelId();
  if (channelId.isEmpty() || !isInitialLoaded()) {
    return;
  }

  QString newest = newestMessageId();
  // Pending (not yet sent) messages carry a local id; only real snowflakes can be acked.
  if (newest.length() < 15) {
    return;
  }
  for (int i = 0; i < newest.length(); ++i) {
    if (!newest.at(i).isDigit()) {
      return;
    }
  }
  if (m_lastAckedByChannel.value(channelId) == newest) {
    return;
  }

  if (m_lastAckedByChannel.size() > 64) {
    m_lastAckedByChannel.clear();
  }
  m_lastAckedByChannel.insert(channelId, newest);
  emit ackRequested(channelId, newest);
}

void ChatController::editMessage(const QString &messageId,
                                 const QString &content) {
  QString channelId = safeCurrentChannelId();
  QString safeMessageId = messageId.trimmed();
  QString trimmedContent = expandEmojis(content.trimmed());
  if (channelId.isEmpty() || safeMessageId.isEmpty() ||
      trimmedContent.isEmpty() || !m_store) {
    return;
  }

  DiscordMessage message;
  message.id = safeMessageId;
  message.channelId = channelId;
  message.guildId = m_currentGuildId;
  message.content = trimmedContent;
  message.editedTimestamp =
      QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
  m_store->updateChatMessage(message);
  emit editMessageRequested(channelId, safeMessageId, trimmedContent);
}

void ChatController::deleteMessage(const QString &messageId) {
  QString channelId = safeCurrentChannelId();
  QString safeMessageId = messageId.trimmed();
  if (channelId.isEmpty() || safeMessageId.isEmpty() || !m_store) {
    return;
  }

  m_store->deleteChatMessage(channelId, safeMessageId);
  if (m_viewingHistory) {
    int index = chatDataModelIndexForMessage(safeMessageId);
    if (m_history.deleteMessage(channelId, safeMessageId) && index >= 0) {
      m_chatDataModel->removeAt(index);
    }
  }
  emit deleteMessageRequested(channelId, safeMessageId);
}

void ChatController::markPendingFailed(const QString &messageId) {
  QString channelId = safeCurrentChannelId();
  QString safeMessageId = messageId.trimmed();
  if (channelId.isEmpty() || safeMessageId.isEmpty() || !m_store) {
    return;
  }

  m_store->markPendingChatMessageFailed(channelId, safeMessageId);
}

void ChatController::copyText(const QString &text) {
  QString safeText = text;
  if (safeText.isEmpty()) {
    return;
  }

  bb::system::Clipboard clipboard;
  clipboard.remove("text/plain");
  clipboard.insert("text/plain", safeText.toUtf8());
}

void ChatController::openAttachment(const QString &url) {
  QString safeUrl = url.trimmed();
  if (safeUrl.isEmpty()) {
    return;
  }

  bb::system::InvokeManager manager;
  bb::system::InvokeRequest request;
  request.setTarget("sys.browser");
  request.setAction("bb.action.OPEN");
  request.setMimeType("text/html");
  request.setUri(safeUrl);
  manager.invoke(request);
}

QString ChatController::avatarSource(const QString &userId,
                                     const QString &avatarHash) {
  QString safeUserId = userId.trimmed();
  QString safeAvatarHash = avatarHash.trimmed();
  if (safeUserId.isEmpty() || safeAvatarHash.isEmpty() || m_client == 0) {
    return QString();
  }

  QString source = m_client->avatarSourceForUser(safeUserId);
  if (source.isEmpty()) {
    m_client->loadUserAvatar(safeUserId, safeAvatarHash);
  }
  return source;
}

QString ChatController::cachedImageSource(const QString &url) {
  QString safeUrl = url.trimmed();
  if (safeUrl.isEmpty()) {
    return QString();
  }

  if (!isRemoteImageUrl(safeUrl)) {
    return safeUrl;
  }

  if (m_cachedAttachmentImages.contains(safeUrl)) {
    return m_cachedAttachmentImages.value(safeUrl);
  }

  QString path = attachmentImageCachePath(safeUrl);
  QFileInfo cachedFile(path);
  if (cachedFile.exists() && cachedFile.size() > 0) {
    QString source = filePreviewSource(path);
    m_cachedAttachmentImages.insert(safeUrl, source);
    return source;
  }

  return QString();
}

void ChatController::requestCachedImage(const QString &url) {
  QString safeUrl = url.trimmed();
  if (safeUrl.isEmpty() || !isRemoteImageUrl(safeUrl) ||
      m_cachedAttachmentImages.contains(safeUrl) ||
      m_loadingAttachmentImages.contains(safeUrl)) {
    return;
  }

  QString path = attachmentImageCachePath(safeUrl);
  QFileInfo cachedFile(path);
  if (cachedFile.exists() && cachedFile.size() > 0) {
    QString source = filePreviewSource(path);
    m_cachedAttachmentImages.insert(safeUrl, source);
    emit attachmentImageCached(safeUrl, source);
    return;
  }

  ensureAttachmentImageWorker();
  if (m_imageWorker == 0) {
    return;
  }

  qDebug() << "[image-cache] request" << safeUrl << "->" << path;
  m_loadingAttachmentImages.insert(safeUrl);
  QMetaObject::invokeMethod(m_imageWorker, "requestImage", Qt::QueuedConnection,
                            Q_ARG(QString, safeUrl), Q_ARG(QString, path),
                            Q_ARG(qint64, 0));
}

void ChatController::cancelCachedImage(const QString &url) {
  QString safeUrl = url.trimmed();
  if (safeUrl.isEmpty() || !m_loadingAttachmentImages.contains(safeUrl) ||
      m_imageWorker == 0) {
    return;
  }

  m_loadingAttachmentImages.remove(safeUrl);
  QMetaObject::invokeMethod(m_imageWorker, "cancelImage", Qt::QueuedConnection,
                            Q_ARG(QString, safeUrl));
}

void ChatController::clearMediaCacheState() {
  m_cachedAttachmentImages.clear();
  m_loadingAttachmentImages.clear();
  m_emojiQueue.clear();
  m_emojiPrefetch.clear();
  m_emojiActive.clear();
  m_emojiGridModel->clear();
  clearPins();
  clearSearch();
  rebuildChatDataModel();
}

void ChatController::onCurrentChannelMessagesChanged() {
  if (m_chatDataModel->size() == 0) {
    rebuildChatDataModel();
  }
}

void ChatController::onChatMessagesReset(const QString &channelId,
                                         const QVariantList &messages) {
  if (m_viewingHistory) {
    return;
  }
  if (channelId != safeCurrentChannelId()) {
    return;
  }

  syncChatDataModel(messages);
  scheduleAck();
}

void ChatController::onChatMessagesPrepended(const QString &channelId,
                                             const QVariantList &messages) {
  if (m_viewingHistory) {
    return;
  }
  if (channelId != safeCurrentChannelId() || messages.isEmpty()) {
    return;
  }

  QVariantList current = currentMessages();
  if (current.size() < messages.size()) {
    syncChatDataModel(current);
    return;
  }

  for (int i = 0; i < messages.size(); ++i) {
    m_chatDataModel->insert(i, prepareMessageForModel(messages.at(i).toMap()));
  }

  int refreshEnd = messages.size();
  if (refreshEnd >= current.size()) {
    refreshEnd = current.size() - 1;
  }
  for (int i = 0; i <= refreshEnd; ++i) {
    if (i >= 0 && i < m_chatDataModel->size() && i < current.size()) {
      QVariantMap rawMessage = current.at(i).toMap();
      // This item may already exist with its avatar loaded; preserve it before
      // rebuilding from raw data (see refreshModelGroupingAround()).
      QString existingAvatarSource =
          m_chatDataModel->value(i).toMap().value("avatarSource").toString();
      if (!existingAvatarSource.isEmpty()) {
        rawMessage["avatarSource"] = existingAvatarSource;
      }
      m_chatDataModel->replace(i, prepareMessageForModel(rawMessage));
    }
  }
}

void ChatController::onChatMessagesBatched(const QString &channelId,
                                           const QVariantList &messages) {
  if (m_viewingHistory) {
    return;
  }
  if (channelId != safeCurrentChannelId()) {
    return;
  }
  scheduleAck();
  for (int i = 0; i < messages.size(); ++i) {
    removeTyper(messages.at(i).toMap().value("authorId").toString());
  }

  QVariantList current = currentMessages();
  int minTouchedIndex = m_chatDataModel->size();
  int maxTouchedIndex = -1;

  for (int i = 0; i < messages.size(); ++i) {
    QVariantMap rawMessage = messages.at(i).toMap();
    int index = chatDataModelIndexForMessage(rawMessage.value("id").toString());
    if (index < 0) {
      index = chatDataModelIndexForNonce(rawMessage.value("nonce").toString());
    }
    // If the message is already in the model, copy its avatarSource over first: the
    // raw AppStore data has none (it is set by onChatAvatarChanged()), and skipping
    // this can wipe a loaded avatar (see prepareMessageForModel()).
    if (index >= 0) {
      QString existingAvatarSource =
          m_chatDataModel->value(index).toMap().value("avatarSource").toString();
      if (!existingAvatarSource.isEmpty()) {
        rawMessage["avatarSource"] = existingAvatarSource;
      }
    }

    QVariantMap item = prepareMessageForModel(rawMessage);
    if (index >= 0) {
      m_chatDataModel->replace(index, item);
    } else {
      if (!current.isEmpty() &&
          !sameMessageIdentity(rawMessage, current.last().toMap())) {
        syncChatDataModel(current);
        return;
      }
      m_chatDataModel->append(item);
      index = m_chatDataModel->size() - 1;
    }

    if (index < minTouchedIndex) {
      minTouchedIndex = index;
    }
    if (index > maxTouchedIndex) {
      maxTouchedIndex = index;
    }
  }

  if (m_chatDataModel->size() != current.size()) {
    syncChatDataModel(current);
    return;
  }

  for (int i = minTouchedIndex - 1; i <= maxTouchedIndex + 1; ++i) {
    if (i < 0 || i >= m_chatDataModel->size() || i >= current.size()) {
      continue;
    }

    QVariantMap rawMessage = current.at(i).toMap();
    QVariantMap existing = m_chatDataModel->value(i).toMap();
    QString existingAvatarSource = existing.value("avatarSource").toString();
    if (!existingAvatarSource.isEmpty()) {
      rawMessage["avatarSource"] = existingAvatarSource;
    }

    QVariantMap grouped = prepareMessageForModel(rawMessage);
    if (!sameMessageIdentity(grouped, existing)) {
      syncChatDataModel(current);
      return;
    }
    m_chatDataModel->replace(i, grouped);
  }
}

void ChatController::onChatMessageAdded(const QString &channelId,
                                        const QVariantMap &message) {
  if (m_viewingHistory) {
    return;
  }
  if (channelId != safeCurrentChannelId()) {
    return;
  }
  scheduleAck();
  removeTyper(message.value("authorId").toString());

  QVariantMap item = prepareMessageForModel(message);
  int index = chatDataModelIndexForMessage(item.value("id").toString());
  if (index >= 0) {
    m_chatDataModel->replace(index, item);
    refreshModelGroupingAround(index);
    return;
  }

  m_chatDataModel->append(item);
  refreshModelGroupingAround(m_chatDataModel->size() - 1);
}

void ChatController::onChatMessageUpdated(const QString &channelId,
                                          const QVariantMap &message) {
  if (m_viewingHistory) {
    return;
  }
  if (channelId != safeCurrentChannelId()) {
    return;
  }

  replaceGroupedMessage(message);
}

void ChatController::onChatMessageDeleted(const QString &channelId,
                                          const QString &messageId) {
  if (m_viewingHistory) {
    return;
  }
  if (channelId != safeCurrentChannelId()) {
    return;
  }

  int index = chatDataModelIndexForMessage(messageId);
  if (index < 0) {
    return;
  }

  syncChatDataModel(currentMessages());
}

void ChatController::onChatAvatarChanged(const QString &userId,
                                         const QString &avatarSource) {
  if (userId.isEmpty() || avatarSource.isEmpty()) {
    return;
  }

  for (int i = 0; i < m_chatDataModel->size(); ++i) {
    QVariantMap message = m_chatDataModel->value(i).toMap();
    if (message.value("authorId").toString() == userId) {
      message["avatarSource"] = avatarSource;
      m_chatDataModel->replace(i, message);
    }
  }
  for (int i = 0; i < m_pinnedDataModel->size(); ++i) {
    QVariantMap message = m_pinnedDataModel->value(i).toMap();
    if (message.value("authorId").toString() == userId) {
      message["avatarSource"] = avatarSource;
      m_pinnedDataModel->replace(i, message);
    }
  }
}

void ChatController::onMemberRolesChanged(const QString &guildId) {
  if (m_store == 0 || m_currentGuildId.isEmpty() ||
      guildId.trimmed() != m_currentGuildId) {
    return;
  }

  for (int i = 0; i < m_chatDataModel->size(); ++i) {
    QVariantMap message = m_chatDataModel->value(i).toMap();
    QString authorId = message.value("authorId").toString();
    if (authorId.isEmpty()) {
      continue;
    }
    QString color = authorColorFor(m_currentGuildId, authorId);
    bool changed = false;
    if (message.value("authorColor").toString() != color) {
      message["authorColor"] = color;
      changed = true;
    }
    QString baseName = message.value("authorBaseName").toString();
    if (!baseName.isEmpty()) {
      QString name = authorNameFor(m_currentGuildId, authorId, baseName);
      if (message.value("author").toString() != name) {
        message["author"] = name;
        changed = true;
      }
    }
    if (changed) {
      m_chatDataModel->replace(i, message);
    }
  }
}

QString ChatController::authorNameFor(const QString &guildId,
                                      const QString &authorId,
                                      const QString &baseName) {
  if (m_store == 0 || guildId.isEmpty() || authorId.isEmpty()) {
    return baseName;
  }
  if (!m_store->hasMemberNick(guildId, authorId)) {
    // REST history carries no member data (same as for role colors): ask the gateway.
    if (m_client != 0) {
      m_client->requestMemberRoles(guildId, authorId);
    }
    return baseName;
  }
  QString nick = m_store->memberNick(guildId, authorId);
  return nick.isEmpty() ? baseName : nick;
}

QString ChatController::authorColorFor(const QString &guildId,
                                       const QString &authorId) {
  const QString defaultColor = "#F2F3F5";
  if (m_store == 0 || guildId.isEmpty() || authorId.isEmpty()) {
    return defaultColor;
  }

  if (!m_store->hasMemberRoles(guildId, authorId)) {
    // REST history carries no member data; ask the gateway (batched and deduplicated
    // in the client). The result comes back through memberRolesChanged().
    if (m_client != 0) {
      m_client->requestMemberRoles(guildId, authorId);
    }
    return defaultColor;
  }

  QString color = m_store->roleColorForMember(guildId, authorId);
  return color.isEmpty() ? defaultColor : color;
}

void ChatController::onAttachmentImageCached(const QString &url,
                                             const QString &path) {
  qDebug() << "[image-cache] cached" << url << "->" << path;
  m_loadingAttachmentImages.remove(url);
  QString source = filePreviewSource(path);
  m_cachedAttachmentImages.insert(url, source);
  onEmojiImageFinished(url, source);
  updateAttachmentImageInModel(m_chatDataModel, url, source, false, false);
  updateAttachmentImageInModel(m_pinnedDataModel, url, source, false, false);
  updateAttachmentImageInModel(m_searchDataModel, url, source, false, false);
  emit attachmentImageCached(url, source);
}

void ChatController::onAttachmentImageFailed(const QString &url) {
  qDebug() << "[image-cache] FAILED" << url;
  m_loadingAttachmentImages.remove(url);
  onEmojiImageFinished(url, QString());
  updateAttachmentImageInModel(m_chatDataModel, url, QString(), false, true);
  updateAttachmentImageInModel(m_pinnedDataModel, url, QString(), false, true);
  updateAttachmentImageInModel(m_searchDataModel, url, QString(), false, true);
  emit attachmentImageFailed(url);
}

QString ChatController::safeCurrentChannelId() const {
  if (!m_currentChannelId.isEmpty()) {
    return m_currentChannelId;
  }

  return m_store ? m_store->selectedChannelId() : QString();
}

QString ChatController::buildPendingMessageId() const {
  // Real Discord clients send a numeric snowflake as the message nonce; a
  // non-numeric value such as "pending-<ms>" is an easy automation tell. Build a
  // snowflake from the current time (ms since the Discord epoch, 2015-01-01) plus a
  // per-process counter in the low 12 bits so two sends in the same ms never collide.
  static quint64 counter = 0;
  const quint64 kDiscordEpochMs = 1420070400000ULL;
  quint64 nowMs = static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());
  quint64 snowflake =
      ((nowMs - kDiscordEpochMs) << 22) | (counter++ & 0xFFFULL);
  return QString::number(snowflake);
}

QVariantMap ChatController::findCachedMessage(const QString &messageId) const {
  QVariantList messages = currentMessages();
  for (int i = 0; i < messages.size(); ++i) {
    QVariantMap message = messages.at(i).toMap();
    if (message.value("id").toString() == messageId) {
      return message;
    }
  }
  return QVariantMap();
}

void ChatController::rebuildChatDataModel() {
  replaceChatDataModel(currentMessages());
}

void ChatController::replaceChatDataModel(const QVariantList &messages) {
  // clear() wipes each message's loaded avatarSource (only in m_chatDataModel);
  // group by authorId first so avatars that are already right need no reload.
  QHash<QString, QString> avatarSourceByAuthorId;
  for (int i = 0; i < m_chatDataModel->size(); ++i) {
    QVariantMap existing = m_chatDataModel->value(i).toMap();
    QString existingAuthorId = existing.value("authorId").toString();
    QString existingAvatarSource = existing.value("avatarSource").toString();
    if (!existingAuthorId.isEmpty() && !existingAvatarSource.isEmpty()) {
      avatarSourceByAuthorId.insert(existingAuthorId, existingAvatarSource);
    }
  }

  m_chatDataModel->clear();
  for (int i = 0; i < messages.size(); ++i) {
    QVariantMap rawMessage = messages.at(i).toMap();
    QString authorId = rawMessage.value("authorId").toString();
    if (!authorId.isEmpty() && avatarSourceByAuthorId.contains(authorId)) {
      rawMessage["avatarSource"] = avatarSourceByAuthorId.value(authorId);
    }
    m_chatDataModel->append(prepareMessageForModel(rawMessage));
  }
  emit chatDataModelChanged();
}

void ChatController::syncChatDataModel(const QVariantList &messages) {
  // A full cache drops its oldest messages as new ones arrive. Remove just those rows:
  // rebuilding the model would throw the reader's scroll position away.
  if (!messages.isEmpty()) {
    int stale = chatDataModelIndexForMessage(
        messages.first().toMap().value("id").toString());
    for (; stale > 0; --stale) {
      m_chatDataModel->removeAt(0);
    }
  }

  int modelSize = m_chatDataModel->size();
  if (messages.size() >= modelSize && modelSize > 0) {
    int appendedCount = messages.size() - modelSize;
    bool prefixMatches = true;
    for (int i = 0; i < modelSize; ++i) {
      if (!sameMessageIdentity(messages.at(i).toMap(),
                               m_chatDataModel->value(i).toMap())) {
        prefixMatches = false;
        break;
      }
    }

    if (prefixMatches) {
      int firstAppendIndex = modelSize;
      for (int i = modelSize; i < messages.size(); ++i) {
        m_chatDataModel->append(prepareMessageForModel(messages.at(i).toMap()));
      }
      int refreshStart = firstAppendIndex - 1;
      if (refreshStart < 0) {
        refreshStart = 0;
      }
      for (int i = refreshStart; i < messages.size(); ++i) {
        QVariantMap rawMessage = messages.at(i).toMap();
        // i may point at an existing item (refreshStart moves back by 1 to refresh
        // grouping); preserve its loaded avatar before rebuilding from raw data.
        if (i < m_chatDataModel->size()) {
          QString existingAvatarSource = m_chatDataModel->value(i)
                                             .toMap()
                                             .value("avatarSource")
                                             .toString();
          if (!existingAvatarSource.isEmpty()) {
            rawMessage["avatarSource"] = existingAvatarSource;
          }
        }
        m_chatDataModel->replace(i, prepareMessageForModel(rawMessage));
      }
      if (appendedCount > 0) {
        return;
      }
    }
  }

  int i = 0;
  while (i < messages.size() && i < m_chatDataModel->size()) {
    QVariantMap existing = m_chatDataModel->value(i).toMap();
    QVariantMap rawMessage = messages.at(i).toMap();
    QString existingAvatarSource = existing.value("avatarSource").toString();
    if (!existingAvatarSource.isEmpty()) {
      rawMessage["avatarSource"] = existingAvatarSource;
    }
    QVariantMap item = prepareMessageForModel(rawMessage);
    QString itemId = item.value("id").toString();
    QString existingId = existing.value("id").toString();
    QString itemNonce = item.value("nonce").toString();
    QString existingNonce = existing.value("nonce").toString();

    if (itemId == existingId ||
        (!itemNonce.isEmpty() && itemNonce == existingId) ||
        (!existingNonce.isEmpty() && existingNonce == itemId) ||
        (!itemNonce.isEmpty() && itemNonce == existingNonce)) {
      m_chatDataModel->replace(i, item);
      ++i;
      continue;
    }

    replaceChatDataModel(messages);
    return;
  }

  while (i < messages.size()) {
    m_chatDataModel->append(prepareMessageForModel(messages.at(i).toMap()));
    ++i;
  }

  if (m_chatDataModel->size() != messages.size()) {
    replaceChatDataModel(messages);
  }
}

QVariantMap ChatController::prepareMessageForModel(const QVariantMap &message) {
  QVariantMap item = message;
  QString authorId = item.value("authorId").toString();
  QString avatarHash = item.value("avatarHash").toString();
  QString attachmentUrl = item.value("attachmentUrl").toString();
  bool attachmentIsImage = item.value("attachmentIsImage").toBool();
  QVariantList attachments = item.value("attachments").toList();
  QString imageSource = item.value("image").toString();
  bool imageFailed = attachmentIsImage && !attachmentUrl.isEmpty() &&
                     item.value("imageLoadFailed").toBool();
  bool imageLoading = attachmentIsImage && !attachmentUrl.isEmpty() &&
                      item.value("imageLoading").toBool();

  if (attachments.isEmpty() && !attachmentUrl.isEmpty()) {
    QVariantMap attachment;
    attachment["url"] = attachmentUrl;
    attachment["filename"] = item.value("attachmentName").toString();
    attachment["isImage"] = attachmentIsImage;
    attachment["width"] = item.value("imageWidth", 0).toInt();
    attachment["height"] = item.value("imageHeight", 0).toInt();
    attachments.append(attachment);
  }

  QVariantList displayAttachments;
  for (int i = 0; i < attachments.size(); ++i) {
    QVariantMap attachment = attachments.at(i).toMap();
    QString url = attachment.value("url").toString();
    bool isImage = attachment.value("isImage").toBool();
    int width = attachment.value("width", 0).toInt();
    int height = attachment.value("height", 0).toInt();
    QString previewUrl = isImage && shouldUseDiscordPreview(width, height)
                             ? discordPreviewUrl(url, width, height)
                             : url;
    QString image = attachment.value("image").toString();
    bool failed = isImage && !url.isEmpty() &&
                  attachment.value("imageLoadFailed").toBool();
    bool loading =
        isImage && !url.isEmpty() && attachment.value("imageLoading").toBool();

    if (isImage && !url.isEmpty()) {
      if (!isRemoteImageUrl(previewUrl)) {
        image = previewUrl;
        loading = false;
        failed = false;
      } else {
        QString cached = cachedImageSource(previewUrl);
        if (!cached.isEmpty()) {
          image = cached;
          loading = false;
          failed = false;
        } else if (!failed) {
          image.clear();
          loading = true;
          requestCachedImage(previewUrl);
        }
      }
    }

    attachment["url"] = url;
    attachment["previewUrl"] = previewUrl;
    attachment["name"] = attachment.value("filename").toString();
    attachment["image"] = image;
    attachment["imageLoading"] = loading;
    attachment["imageLoadFailed"] = failed;
    attachment["isImage"] = isImage;
    attachment["width"] = width;
    attachment["height"] = height;
    double ratio = 16.0 / 9.0;
    if (width > 0 && height > 0) {
      ratio = static_cast<double>(width) / static_cast<double>(height);
    }
    double displayWidth = static_cast<double>(width) / 10.0;
    if (displayWidth <= 0.0) {
      displayWidth = 50.4;
    }
    double displayHeight = displayWidth / ratio;
    if (displayHeight > 43.2) {
      displayHeight = 43.2;
      displayWidth = displayHeight * ratio;
    }
    if (displayWidth < 16.8) {
      displayWidth = 16.8;
      displayHeight = displayWidth / ratio;
      if (displayHeight > 43.2) {
        displayHeight = 43.2;
      }
    }
    attachment["displayWidthDu"] = displayWidth;
    attachment["displayHeightDu"] = displayHeight;
    displayAttachments.append(attachment);

    if (i == 0) {
      attachmentUrl = url;
      attachmentIsImage = isImage;
      imageSource = image;
      imageLoading = loading;
      imageFailed = failed;
      item["attachmentName"] = attachment.value("name").toString();
      item["imageWidth"] = attachment.value("width", 0).toInt();
      item["imageHeight"] = attachment.value("height", 0).toInt();
    }
  }

  if (!authorId.isEmpty()) {
    QString avatarSource =
        m_cachedAttachmentImages.value(QString("avatar:%1").arg(authorId));
    if (avatarSource.isEmpty() && m_client != 0) {
      avatarSource = m_client->avatarSourceForUser(authorId);
      if (avatarSource.isEmpty() && !avatarHash.isEmpty()) {
        m_client->loadUserAvatar(authorId, avatarHash);
      }
    }
    if (avatarSource.isEmpty()) {
      // No new avatar yet: keep the avatarSource already on the input item. "message"
      // may be raw store data without it, and clearing it would blank a correct avatar
      // while another message by the same author is still loading.
      avatarSource = item.value("avatarSource").toString();
      item["avatarSource"] = avatarSource;
    } else {
      item["avatarSource"] = avatarSource;
      m_cachedAttachmentImages.insert(QString("avatar:%1").arg(authorId),
                                      avatarSource);
    }
  }

  if (displayAttachments.isEmpty() && attachmentIsImage &&
      !attachmentUrl.isEmpty()) {
    if (!isRemoteImageUrl(attachmentUrl)) {
      imageSource = attachmentUrl;
      imageLoading = false;
      imageFailed = false;
    } else {
      QString cached = cachedImageSource(attachmentUrl);
      if (!cached.isEmpty()) {
        imageSource = cached;
        imageLoading = false;
        imageFailed = false;
      } else if (!imageFailed) {
        imageSource.clear();
        imageLoading = true;
        requestCachedImage(attachmentUrl);
      }
    }
  }

  item["id"] = item.value("id").toString();
  item["author"] = item.value("author").toString();
  item["authorId"] = authorId;
  item["ownMessage"] =
      !authorId.isEmpty() && m_store && authorId == m_store->currentUserId();
  item["initials"] = item.value("initials").toString();
  item["avatarHash"] = avatarHash;
  // Not overwriting from item.value("avatarSource"): the block above already set it
  // (new or preserved), and re-reading depended on field order.
  item["avatarColor"] = item.value("avatarColor", "#5865F2").toString();
  if (item.value("avatarColor").toString().isEmpty()) {
    item["avatarColor"] = "#5865F2";
  }
  item["time"] = item.value("time", "Now").toString();
  item["timestampMs"] = item.value("timestampMs");
  item["message"] = item.value("message").toString();
  item["messageHtml"] = item.value("messageHtml").toString();
  // ImageView only accepts local sources (file://, asset://, local://), not http(s),
  // so custom-emoji URLs go through the disk-cache pipeline
  // (cachedImageSource()/requestCachedImage()) like attachments.
  QVariantList rawEmojiSegments = item.value("emojiSegments").toList();
  QVariantList resolvedEmojiSegments;
  for (int i = 0; i < rawEmojiSegments.size(); ++i) {
    QVariantMap segment = rawEmojiSegments.at(i).toMap();
    QString remoteUrl = segment.value("url").toString();
    if (!remoteUrl.isEmpty() && isRemoteImageUrl(remoteUrl)) {
      QString cached = cachedImageSource(remoteUrl);
      if (!cached.isEmpty()) {
        segment["url"] = cached;
      } else {
        // Not cached yet: leave "url" empty (blank slot) and start the download.
        // onAttachmentImageCached patches the path in via updateAttachmentImageInModel().
        segment["url"] = QString();
        requestCachedImage(remoteUrl);
      }
    }
    resolvedEmojiSegments.append(segment);
  }
  item["emojiSegments"] = resolvedEmojiSegments;
  item["emojiOnly"] = item.value("emojiOnly").toBool();
  item["replyAuthor"] = item.value("replyAuthor").toString();
  item["replyMessage"] = item.value("replyMessage").toString();
  item["replyMessageHtml"] = item.value("replyMessageHtml").toString();
  item["image"] = imageSource;
  item["imageLoading"] = imageLoading;
  item["imageLoadFailed"] = imageFailed;
  item["imageWidth"] = item.value("imageWidth", 0).toInt();
  item["imageHeight"] = item.value("imageHeight", 0).toInt();
  item["attachmentUrl"] = attachmentUrl;
  item["attachmentName"] = item.value("attachmentName").toString();
  item["attachmentIsImage"] = attachmentIsImage;
  item["attachments"] = displayAttachments;
  item["pending"] = item.value("pending").toBool();
  item["failed"] = item.value("failed").toBool();
  item["edited"] = item.value("edited").toBool();
  item["isGroupStart"] = item.value("isGroupStart", true).toBool();
  item["isGroupEnd"] = item.value("isGroupEnd", true).toBool();
  item["showAvatar"] = item.value("showAvatar", true).toBool();
  item["showUsername"] = item.value("showUsername", true).toBool();
  item["showTimestamp"] = item.value("showTimestamp", true).toBool();
  // Resolve the channel-mention tokens left by MarkdownParser (U+E013 id U+E012
  // fallbackName U+E013) to the cached channel name, and expose the distinct channels
  // as "channelMentions" ([{id, name}], max 3) so MessageBubble can offer tap targets.
  {
    QString html = item.value("messageHtml").toString();
    const QChar marker(0xE013);
    if (html.contains(marker)) {
      QVariantList channelMentions;
      QString resolved;
      int pos = 0;
      while (pos < html.length()) {
        int start = html.indexOf(marker, pos);
        if (start < 0) {
          resolved += html.mid(pos);
          break;
        }
        int end = html.indexOf(marker, start + 1);
        if (end < 0) {
          resolved += html.mid(pos);
          break;
        }
        resolved += html.mid(pos, start - pos);
        QString inner = html.mid(start + 1, end - start - 1);
        QString channelId = inner.section(QChar(0xE012), 0, 0);
        // rawName feeds the chip Label (plain text); htmlName feeds messageHtml.
        // MarkdownParser already HTML-escaped the fallback name; the cache name is not.
        QString rawName = m_client->channelNameForId(channelId);
        QString htmlName;
        if (!rawName.isEmpty()) {
          htmlName = MarkdownParser::escapeHtml(rawName);
        } else {
          rawName = inner.section(QChar(0xE012), 1);
          htmlName = rawName;
          if (rawName.isEmpty()) {
            rawName = QString("unknown");
            htmlName = rawName;
          }
        }
        resolved += htmlName;

        bool known = false;
        for (int i = 0; i < channelMentions.size(); ++i) {
          if (channelMentions.at(i).toMap().value("id").toString() == channelId) {
            known = true;
            break;
          }
        }
        if (!known && channelMentions.size() < 3) {
          QVariantMap mention;
          mention["id"] = channelId;
          mention["name"] = rawName;
          mention["isForum"] = m_client->isForumLikeChannel(channelId);
          channelMentions.append(mention);
        }
        pos = end + 1;
      }
      item["messageHtml"] = resolved;
      item["channelMentions"] = channelMentions;
    }
  }

  // 7 = member join: ChatCard.qml draws it as a system line (see itemType()).
  item["messageType"] = item.value("messageType", item.value("type")).toInt();
  item["joinVariant"] = item.value("joinVariant", -1).toInt();

  // Whether this message pings the current user (@everyone/@here, direct mention or
  // a held role); mirrors GatewayHandler::gatewayMessageMentionsCurrentUser().
  // Drives the yellow highlight in MessageBubble.qml; own messages are excluded.
  bool mentionsCurrentUser = false;
  if (m_store != 0 && authorId != m_store->currentUserId()) {
    if (item.value("mentionEveryone").toBool()) {
      mentionsCurrentUser = true;
    } else {
      QString currentUserId = m_store->currentUserId();
      QVariantList mentions = item.value("mentions").toList();
      for (int i = 0; i < mentions.size() && !mentionsCurrentUser; ++i) {
        if (mentions.at(i).toMap().value("id").toString() == currentUserId) {
          mentionsCurrentUser = true;
        }
      }
      if (!mentionsCurrentUser) {
        QString guildId = item.value("guildId").toString();
        QStringList mentionRoleIds =
            item.value("mentionRoleIds").toStringList();
        if (!guildId.isEmpty() && !mentionRoleIds.isEmpty()) {
          QStringList myRoleIds =
              m_store->currentUserRoleIdsForGuild(guildId);
          for (int i = 0; i < mentionRoleIds.size() && !mentionsCurrentUser;
               ++i) {
            if (myRoleIds.contains(mentionRoleIds.at(i))) {
              mentionsCurrentUser = true;
            }
          }
        }
      }
    }
  }
  item["mentionsCurrentUser"] = mentionsCurrentUser;

  // Name color from the author's role (guild chats only). REST history messages have
  // no guild_id, so fall back to the open chat's guild.
  QString colorGuildId = item.value("guildId").toString();
  if (colorGuildId.isEmpty()) {
    colorGuildId = m_currentGuildId;
  }
  item["authorColor"] = authorColorFor(colorGuildId, authorId);

  // Server nickname instead of the account name. Keep the original so it can be restored
  // when the nickname is removed (see onMemberRolesChanged()).
  QString baseName = item.value("authorBaseName").toString();
  if (baseName.isEmpty()) {
    baseName = item.value("author").toString();
  }
  item["authorBaseName"] = baseName;
  item["author"] = authorNameFor(colorGuildId, authorId, baseName);

  return item;
}

int ChatController::chatDataModelIndexForMessage(
    const QString &messageId) const {
  if (messageId.isEmpty()) {
    return -1;
  }

  for (int i = 0; i < m_chatDataModel->size(); ++i) {
    QVariantMap message = m_chatDataModel->value(i).toMap();
    if (message.value("id").toString() == messageId) {
      return i;
    }
  }
  return -1;
}

int ChatController::chatDataModelIndexForNonce(const QString &nonce) const {
  if (nonce.isEmpty()) {
    return -1;
  }

  for (int i = 0; i < m_chatDataModel->size(); ++i) {
    QVariantMap message = m_chatDataModel->value(i).toMap();
    if (message.value("nonce").toString() == nonce) {
      return i;
    }
  }
  return -1;
}

void ChatController::replaceGroupedMessage(const QVariantMap &message) {
  QVariantMap item = prepareMessageForModel(message);
  QString messageId = item.value("id").toString();
  int index = chatDataModelIndexForMessage(messageId);
  if (index < 0) {
    index = chatDataModelIndexForNonce(item.value("nonce").toString());
  }
  if (index < 0) {
    m_chatDataModel->append(item);
    return;
  }

  m_chatDataModel->replace(index, item);
  refreshModelGroupingAround(index);
}

bool ChatController::sameMessageIdentity(const QVariantMap &left,
                                         const QVariantMap &right) const {
  QString leftId = left.value("id").toString();
  QString rightId = right.value("id").toString();
  QString leftNonce = left.value("nonce").toString();
  QString rightNonce = right.value("nonce").toString();

  return leftId == rightId || (!leftNonce.isEmpty() && leftNonce == rightId) ||
         (!rightNonce.isEmpty() && rightNonce == leftId) ||
         (!leftNonce.isEmpty() && leftNonce == rightNonce);
}

void ChatController::refreshModelGroupingAround(int index) {
  QVariantList messages = currentMessages();
  for (int i = index - 1; i <= index + 1; ++i) {
    if (i < 0 || i >= m_chatDataModel->size() || i >= messages.size()) {
      continue;
    }

    QVariantMap rawMessage = messages.at(i).toMap();
    // messages.at(i) is raw AppStore data without "avatarSource"; copy it over before
    // prepareMessageForModel() so replace() does not clear a loaded avatar.
    QVariantMap existing = m_chatDataModel->value(i).toMap();
    QString existingAvatarSource = existing.value("avatarSource").toString();
    if (!existingAvatarSource.isEmpty()) {
      rawMessage["avatarSource"] = existingAvatarSource;
    }

    QVariantMap grouped = prepareMessageForModel(rawMessage);
    if (sameMessageIdentity(grouped, existing)) {
      m_chatDataModel->replace(i, grouped);
    }
  }
}

void ChatController::updateAttachmentImageInModel(
    bb::cascades::ArrayDataModel *model, const QString &url,
                                                  const QString &image,
                                                  bool loading, bool failed) {
  if (url.isEmpty()) {
    return;
  }

  for (int i = 0; i < model->size(); ++i) {
    QVariantMap message = model->value(i).toMap();
    bool topLevelChanged = message.value("attachmentUrl").toString() == url;
    if (topLevelChanged) {
      message["image"] = image;
      message["imageLoading"] = loading;
      message["imageLoadFailed"] = failed;
    }

    QVariantList attachments = message.value("attachments").toList();
    bool changed = false;
    for (int j = 0; j < attachments.size(); ++j) {
      QVariantMap attachment = attachments.at(j).toMap();
      bool matches = attachment.value("url").toString() == url ||
                     attachment.value("previewUrl").toString() == url;
      if (matches) {
        attachment["image"] = image;
        attachment["imageLoading"] = loading;
        attachment["imageLoadFailed"] = failed;
        attachments[j] = attachment;
        changed = true;
        if (j == 0 && message.value("attachmentUrl").toString() ==
                          attachment.value("url").toString()) {
          message["image"] = image;
          message["imageLoading"] = loading;
          message["imageLoadFailed"] = failed;
          topLevelChanged = true;
        }
      }
    }

    // Also match emojiSegments (by id; the CDN URL is recomputed via
    // EmojiUtils::cdnUrl()), not just attachments. Otherwise an uncached custom emoji
    // stays blank until the row is re-prepared.
    QVariantList emojiSegments = message.value("emojiSegments").toList();
    bool emojiChanged = false;
    for (int j = 0; j < emojiSegments.size(); ++j) {
      QVariantMap segment = emojiSegments.at(j).toMap();
      QString segmentId = segment.value("id").toString();
      if (segmentId.isEmpty()) {
        continue;
      }
      bool segmentAnimated = segment.value("animated").toBool();
      if (EmojiUtils::cdnUrl(segmentId, segmentAnimated) != url) {
        continue;
      }
      segment["url"] = failed ? QString() : image;
      emojiSegments[j] = segment;
      emojiChanged = true;
    }
    if (emojiChanged) {
      message["emojiSegments"] = emojiSegments;
      changed = true;
    }

    if (changed || topLevelChanged) {
      message["attachments"] = attachments;
      model->replace(i, message);
    }
  }
}

QString ChatController::filePreviewSource(const QString &filePath) const {
  return QUrl::fromLocalFile(filePath).toString();
}

QString ChatController::fileContentType(const QString &filePath) const {
  QString suffix = QFileInfo(filePath).suffix().toLower();
  if (suffix == "png") {
    return "image/png";
  }
  if (suffix == "jpg" || suffix == "jpeg") {
    return "image/jpeg";
  }
  if (suffix == "gif") {
    return "image/gif";
  }
  if (suffix == "webp") {
    return "image/webp";
  }
  if (suffix == "bmp") {
    return "image/bmp";
  }
  return "application/octet-stream";
}

bool ChatController::isImageFile(const QString &filePath) const {
  return fileContentType(filePath).startsWith("image/");
}

QVariantMap
ChatController::pendingAttachmentMap(const QString &filePath) const {
  QFileInfo fileInfo(filePath);
  bool image = isImageFile(filePath);
  QVariantMap attachment;
  attachment["path"] = filePath;
  attachment["name"] = fileInfo.fileName();
  attachment["preview"] = image ? filePreviewSource(filePath) : QString();
  attachment["isImage"] = image;
  attachment["size"] = static_cast<int>(fileInfo.size());
  return attachment;
}

bool ChatController::appendPendingAttachment(const QString &filePath) {
  QString safePath = filePath.trimmed();
  if (safePath.startsWith("file://")) {
    safePath = QUrl(safePath).toLocalFile();
  }

  QFileInfo fileInfo(safePath);
  if (safePath.isEmpty() || !fileInfo.exists() || !fileInfo.isFile()) {
    m_pendingAttachmentError = tr("Attachment file not found");
    return false;
  }

  QString absolutePath = fileInfo.absoluteFilePath();
  if (m_pendingAttachmentPaths.contains(absolutePath)) {
    return false;
  }

  if (fileInfo.size() > kMaxPendingAttachmentBytes) {
    m_pendingAttachmentError = tr("Attachment is too large");
    return false;
  }

  if (m_pendingAttachmentPaths.size() >= kMaxPendingAttachments) {
    m_pendingAttachmentError = tr("Maximum 10 attachments");
    return false;
  }

  m_pendingAttachmentPaths.append(absolutePath);
  m_pendingAttachmentError.clear();
  return true;
}

void ChatController::rebuildPendingAttachmentsModel() {
  m_pendingAttachmentsModel->clear();
  for (int i = 0; i < m_pendingAttachmentPaths.size(); ++i) {
    QVariantMap attachment =
        pendingAttachmentMap(m_pendingAttachmentPaths.at(i));
    attachment["index"] = i;
    m_pendingAttachmentsModel->append(attachment);
  }
}

void ChatController::syncPrimaryPendingAttachment() {
  if (m_pendingAttachmentPaths.isEmpty()) {
    m_pendingAttachmentPath.clear();
    m_pendingAttachmentName.clear();
    m_pendingAttachmentPreview.clear();
    m_pendingAttachmentIsImage = false;
    return;
  }

  m_pendingAttachmentPath = m_pendingAttachmentPaths.first();
  QFileInfo fileInfo(m_pendingAttachmentPath);
  if (m_pendingAttachmentPaths.size() == 1) {
    m_pendingAttachmentName = fileInfo.fileName();
  } else {
    m_pendingAttachmentName =
        tr("%1 files").arg(m_pendingAttachmentPaths.size());
  }
  m_pendingAttachmentIsImage = isImageFile(m_pendingAttachmentPath);
  m_pendingAttachmentPreview = m_pendingAttachmentIsImage
                                   ? filePreviewSource(m_pendingAttachmentPath)
                                   : QString();
}

bool ChatController::isRemoteImageUrl(const QString &url) const {
  QString safeUrl = url.trimmed().toLower();
  return safeUrl.startsWith("https://") || safeUrl.startsWith("http://");
}

QString ChatController::attachmentImageCachePath(const QString &url) const {
  QByteArray hash =
      QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex();
  QString suffix = QFileInfo(QUrl(url).path()).suffix().toLower();
  if (suffix.isEmpty()) {
    suffix = "img";
  }

  QDir dir(QDir::homePath());
  return dir.absoluteFilePath(QString("cache/chat-image-cache/%1.%2")
                                  .arg(QString::fromLatin1(hash))
                                  .arg(suffix));
}

void ChatController::ensureAttachmentImageWorker() {
  if (m_imageWorker != 0) {
    return;
  }

  m_imageThread = new QThread(this);
  m_imageWorker = new AttachmentImageCacheWorker();
  m_imageWorker->moveToThread(m_imageThread);

  connect(m_imageThread, SIGNAL(finished()), m_imageWorker,
          SLOT(deleteLater()));
  connect(m_imageWorker, SIGNAL(imageCached(QString, QString)), this,
          SLOT(onAttachmentImageCached(QString, QString)));
  connect(m_imageWorker, SIGNAL(imageFailed(QString)), this,
          SLOT(onAttachmentImageFailed(QString)));

  m_imageThread->start();
}
