#ifndef AppStore_HPP_
#define AppStore_HPP_

#include <QHash>
#include <QMap>
#include <QSet>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "client/MessageCache.hpp"

#include "models/Models.hpp"

class AppStore : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY loggedInChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(bool dataLoading READ dataLoading NOTIFY dataLoadingChanged)
  Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
  Q_PROPERTY(
      QString currentUserName READ currentUserName NOTIFY currentUserChanged)
  Q_PROPERTY(QString currentUserId READ currentUserId NOTIFY currentUserChanged)
  Q_PROPERTY(
      QString currentUserTag READ currentUserTag NOTIFY currentUserChanged)
  Q_PROPERTY(QString currentUserAvatarSource READ currentUserAvatarSource NOTIFY
                 currentUserChanged)
  Q_PROPERTY(QVariantList guilds READ guilds NOTIFY guildsChanged)
  Q_PROPERTY(
      QVariantList guildFolders READ guildFolders NOTIFY guildFoldersChanged)
  Q_PROPERTY(QVariantList dmChannels READ dmChannels NOTIFY dmChannelsChanged)
  Q_PROPERTY(
      QVariantList guildChannels READ guildChannels NOTIFY guildChannelsChanged)
  // Active threads of the selected guild by parent channelId. QML reads them via
  // discordClient.threadsForChannel(); this property mainly exposes
  // channelThreadsChanged.
  Q_PROPERTY(QVariantMap channelThreadsByParentId READ channelThreadsByParentId
                 NOTIFY channelThreadsChanged)
  Q_PROPERTY(
      QString selectedGuildId READ selectedGuildId NOTIFY selectionChanged)
  Q_PROPERTY(
      QString selectedChannelId READ selectedChannelId NOTIFY selectionChanged)
  Q_PROPERTY(QVariantList currentChannelMessages READ currentChannelMessages
                 NOTIFY currentChannelMessagesChanged)
  Q_PROPERTY(bool chatInitialLoaded READ chatInitialLoaded NOTIFY
                 currentChatStateChanged)
  Q_PROPERTY(bool chatLoadingInitial READ chatLoadingInitial NOTIFY
                 currentChatStateChanged)
  Q_PROPERTY(bool chatLoadingBefore READ chatLoadingBefore NOTIFY
                 currentChatStateChanged)
  Q_PROPERTY(bool chatHasMoreBefore READ chatHasMoreBefore NOTIFY
                 currentChatStateChanged)
  Q_PROPERTY(QString chatOldestMessageId READ chatOldestMessageId NOTIFY
                 currentChatStateChanged)
  Q_PROPERTY(QString chatNewestMessageId READ chatNewestMessageId NOTIFY
                 currentChatStateChanged)

public:
  explicit AppStore(QObject *parent = 0);

  bool loggedIn() const;
  bool busy() const;
  bool dataLoading() const;
  QString statusText() const;
  QString currentUserName() const;
  QString currentUserId() const;
  QString currentUserTag() const;
  QString currentUserAvatarSource() const;
  QVariantList guilds() const;
  QVariantList guildFolders() const;
  QVariantList dmChannels() const;
  QVariantList guildChannels() const;
  QVariantMap channelThreadsByParentId() const;
  QString selectedGuildId() const;
  QString selectedChannelId() const;
  QVariantList currentChannelMessages() const;
  bool chatInitialLoaded() const;
  bool chatLoadingInitial() const;
  bool chatLoadingBefore() const;
  bool chatHasMoreBefore() const;
  QString chatOldestMessageId() const;
  QString chatNewestMessageId() const;

  Q_INVOKABLE void selectHome();
  Q_INVOKABLE void selectGuild(const QString &guildId);
  Q_INVOKABLE void selectChannel(const QString &channelId);
  // Clears only the channel selection, keeping the guild (used by backRequested on
  // the chat page, see ChatController::closeChannel()). Without it,
  // "is the user looking at this channel" checks (guild-badge recompute,
  // GatewayHandler's isCurrentlyOpenChannel) kept treating later messages as read.
  Q_INVOKABLE void clearChannelSelection();
  Q_INVOKABLE QVariantList messagesForChannel(const QString &channelId) const;
  Q_INVOKABLE bool isChatInitialLoaded(const QString &channelId) const;
  Q_INVOKABLE bool isChatLoadingInitial(const QString &channelId) const;
  Q_INVOKABLE bool isChatLoadingBefore(const QString &channelId) const;
  Q_INVOKABLE bool hasMoreChatBefore(const QString &channelId) const;
  QStringList loadedChatChannelIds() const;
  Q_INVOKABLE QString oldestChatMessageId(const QString &channelId) const;
  Q_INVOKABLE QString newestChatMessageId(const QString &channelId) const;
  Q_INVOKABLE void clearSession();

  // Current user's role IDs in a guild (from the self member object). Used to
  // detect role mentions for Hub notifications. Empty if no data yet.
  Q_INVOKABLE QStringList currentUserRoleIdsForGuild(const QString &guildId) const;
  // Whether channelId got a message while another guild was open (or before any
  // guild was opened). updateGuildChannelUnread() cannot mark it then, so it is
  // tracked here and applied by onGuildChannelsLoaded().
  Q_INVOKABLE bool isChannelMarkedUnread(const QString &channelId) const;
  int channelMentionCount(const QString &channelId) const;
  // Guild id -> mention total, with an entry for every guild that has an unread channel.
  QHash<QString, int> guildMentionTotals() const;
  QString lastRead(const QString &channelId) const;
  void setLastRead(const QString &channelId, const QString &messageId);
  bool isChannelMuted(const QString &channelId) const;
  void markChannelBadge(const QString &channelId, const QString &guildId,
                        int addedMentions);
  void resetBadges(const QSet<QString> &mutedIds);

  // Full role list for a guild (from "roles"). Items are QVariantMaps: id, name,
  // color ("#RRGGBB" or empty), position, hoisted. Used by ChannelMemberList.qml.
  // Empty if no data yet.
  Q_INVOKABLE QVariantList guildRolesForGuild(const QString &guildId) const;

  // Role IDs of guild members, cached from MESSAGE_CREATE.member, GUILD_MEMBERS_CHUNK,
  // member-list SYNC and GUILD_MEMBER_UPDATE. false = nothing known about this member yet
  // (not the same as "has no roles"). The current user is answered from the self-member data.
  Q_INVOKABLE bool hasMemberRoles(const QString &guildId,
                                  const QString &userId) const;
  // Server nickname of a member. hasMemberNick() is false until the gateway has told us
  // about this member (an empty memberNick() with hasMemberNick() true means "no nickname").
  Q_INVOKABLE bool hasMemberNick(const QString &guildId,
                                 const QString &userId) const;
  Q_INVOKABLE QString memberNick(const QString &guildId,
                                 const QString &userId) const;
  // "#RRGGBB" of the member's highest-position role that has a color (how the official
  // client colors names). Empty if the member is unknown or none of their roles is colored.
  Q_INVOKABLE QString roleColorForMember(const QString &guildId,
                                         const QString &userId) const;

  // Flattened member list (DiscordMember) for a channel, from the GUILD_MEMBER_LIST_UPDATE
  // "SYNC" op. Keyed by channelId, since Discord scopes member lists by channel
  // permissions. Items: userId, displayName, avatarUrl, status, primaryRoleId.
  // Empty if no data yet.
  Q_INVOKABLE QVariantList memberListForChannel(const QString &channelId) const;

public Q_SLOTS:
  void clearMediaCacheState();

  void setLoggedIn(bool loggedIn);
  void setBusy(bool busy);
  void setDataLoading(bool dataLoading);
  void setStatusText(const QString &statusText);
  void setCurrentUser(const DiscordUser &user);
  void setCurrentUserAvatarSource(const QString &avatarSource);
  void setGuilds(const QVariantList &guilds);
  void setGuildFolders(const QVariantList &folders);
  void reorderGuilds(const QVariantList &guilds);
  void updateGuildIcon(const QString &guildId, const QString &iconSource);
  void updateDmAvatar(const QString &channelId, const QString &avatarSource);
  void updateDmAvatar2(const QString &channelId, const QString &avatarSource);
  void updateDmStatus(const QString &channelId, const QString &status,
                      const QString &statusColor);
  void notifyChatAvatarChanged(const QString &userId,
                               const QString &avatarSource);
  void setDmChannels(const QVariantList &dmChannels);
  void appendDmChannels(const QVariantList &channels);
  void setGuildChannels(const QVariantList &channels);
  void setChannelThreadsByParentId(const QVariantMap &threadsByParentId);
  void appendGuildChannels(const QVariantList &channels);
  void setChatLoadingInitial(const QString &channelId, bool loading);
  void setChatLoadingBefore(const QString &channelId, bool loading);
  void setChatHasMoreBefore(const QString &channelId, bool hasMore);
  void setInitialChatMessages(const QString &channelId, const QString &guildId,
                              const QList<DiscordMessage> &messages,
                              bool hasMoreBefore);
  void prependOlderChatMessages(const QString &channelId,
                                const QList<DiscordMessage> &messages,
                                bool hasMoreBefore);
  void addOrReplaceChatMessage(const DiscordMessage &message);
  void addOrReplaceChatMessages(const QList<DiscordMessage> &messages);
  void updateChatMessage(const DiscordMessage &message);
  void deleteChatMessage(const QString &channelId, const QString &messageId);
  QString addPendingChatMessage(const DiscordMessage &message);
  void markPendingChatMessageFailed(const QString &channelId,
                                    const QString &messageId);
  void clearChatCache();
  void setCurrentUserRoleIdsForGuild(const QString &guildId,
                                     const QStringList &roleIds);
  // Mark/clear a channel's "unseen message from a guild that was not open" state (see isChannelMarkedUnread()).
  void markChannelUnread(const QString &channelId);
  void clearChannelUnread(const QString &channelId);

  // Full replace of a guild's role list (not a per-item patch).
  void setGuildRoles(const QString &guildId, const QVariantList &roles);
  // Merges userId -> roleIds into the member-role cache and emits memberRolesChanged()
  // once, only if something actually changed.
  void setMemberRoles(const QString &guildId,
                      const QMap<QString, QStringList> &rolesByUserId);
  // Merges userId -> nickname (empty = no nickname) and emits memberNicksChanged() once if
  // something changed.
  void setMemberNicks(const QString &guildId,
                      const QMap<QString, QString> &nicksByUserId);

  // Full replace of a channel's member list; only for the "SYNC" op (a full snapshot).
  // INSERT/UPDATE/DELETE incremental ops are not handled.
  void setMemberListForChannel(const QString &channelId,
                               const QVariantList &members);

Q_SIGNALS:
  void loggedInChanged(bool loggedIn);
  void busyChanged(bool busy);
  void dataLoadingChanged(bool dataLoading);
  void statusTextChanged(const QString &statusText);
  void currentUserChanged();
  void guildsChanged();
  void guildFoldersChanged();
  void guildsReordered();
  void guildIconChanged(const QString &guildId, const QString &iconSource);
  void dmChannelsChanged();
  void dmChannelsAppended(const QVariantList &channels);
  void dmAvatarChanged(const QString &channelId, const QString &avatarSource);
  void dmAvatar2Changed(const QString &channelId, const QString &avatarSource);
  void dmStatusChanged(const QString &channelId, const QString &status,
                       const QString &statusColor);
  void guildChannelsChanged();
  void guildChannelsAppended(const QVariantList &channels);
  void channelThreadsChanged();
  void selectionChanged();
  void currentChannelMessagesChanged();
  void currentChatStateChanged();
  void chatMessagesReset(const QString &channelId,
                         const QVariantList &messages);
  void chatMessagesPrepended(const QString &channelId,
                             const QVariantList &messages);
  void chatMessagesBatched(const QString &channelId,
                           const QVariantList &messages);
  void chatMessageAdded(const QString &channelId, const QVariantMap &message);
  void chatMessageUpdated(const QString &channelId, const QVariantMap &message);
  void chatMessageDeleted(const QString &channelId, const QString &messageId);
  void chatAvatarChanged(const QString &userId, const QString &avatarSource);
  void guildRolesChanged(const QString &guildId);
  // Member role data for the guild changed; chat name colors may need a refresh.
  void memberRolesChanged(const QString &guildId);
  void memberNicksChanged(const QString &guildId);
  void memberListChanged(const QString &channelId);

private:
  bool m_loggedIn;
  bool m_busy;
  bool m_dataLoading;
  QString m_statusText;
  DiscordUser m_currentUser;
  QString m_currentUserAvatarSource;
  QVariantList m_guilds;
  QVariantList m_guildFolders;
  QVariantList m_dmChannels;
  QVariantList m_guildChannels;
  QVariantMap m_channelThreadsByParentId;
  QString m_selectedGuildId;
  QString m_selectedChannelId;
  MessageCache m_messageCache;
  QMap<QString, QStringList> m_currentUserRoleIdsByGuildId;
  QMap<QString, QVariantList> m_guildRolesByGuildId;
  QMap<QString, QMap<QString, QStringList> > m_memberRoleIdsByGuildId;
  QMap<QString, QMap<QString, QString> > m_memberNicksByGuildId;
  QMap<QString, QVariantList> m_memberListByChannelId;
  // Channels marked unread while another guild was open (see markChannelUnread()).
  QSet<QString> m_unreadChannelIds;
  QHash<QString, QString> m_unreadGuildByChannel;
  QHash<QString, int> m_mentionsByChannel;
  QHash<QString, QString> m_lastReadByChannel;
  QSet<QString> m_mutedIds;
};

#endif /* AppStore_HPP_ */
