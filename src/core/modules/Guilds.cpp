#include "../client/PermissionUtils.hpp"
#include <QHash>
#include <QSet>
#include "Guilds.hpp"

#include "../AppStore.hpp"
#include "../Client.hpp"
#include "../client/AvatarManager.hpp"
#include "../client/ItemMapper.hpp"
#include "../client/SortUtils.hpp"
#include "../discord/GatewayWorker.hpp"
#include "../discord/NetworkWorker.hpp"
#include "FeatureConstants.hpp"

#include <QDebug>
#include <QMetaObject>

void DiscordClient::loadMainData() {
  if (!m_loggedIn || m_token.trimmed().isEmpty()) {
    return;
  }

  if (m_store) {
    m_store->setGuildFolders(m_guildFolders);
    m_store->setGuilds(m_guilds);
  }

  if (m_guilds.isEmpty()) {
    loadGuilds();
  } else if (m_dmChannels.isEmpty()) {
    loadMoreDmChannels();
  }
}

void DiscordClient::loadGuilds() {
  if (m_loadingGuilds || m_loadingDmChannels || m_loadingGuildChannels ||
      !m_guildsHasMore || m_token.trimmed().isEmpty()) {
    return;
  }

  m_loadingGuilds = true;
  updateDataLoading();
  setStatusText("Loading servers...");
  if (m_networkWorker != 0) {
    QMetaObject::invokeMethod(m_networkWorker, "fetchGuilds",
                              Qt::QueuedConnection, Q_ARG(QString, m_token),
                              Q_ARG(int, kGuildPageSize),
                              Q_ARG(QString, m_lastGuildId));
  }
}

void DiscordClient::loadGuildIcon(const QString &guildId) {
  QString safeGuildId = guildId.trimmed();
  if (safeGuildId.isEmpty()) {
    return;
  }

  for (int i = 0; i < m_guilds.size(); ++i) {
    QVariantMap guild = m_guilds.at(i).toMap();
    if (guild.value("id").toString() == safeGuildId) {
      m_avatarManager->queueGuildIcon(
          safeGuildId, guild.value("iconHash").toString(), m_loadedGuildIconIds,
          m_guildIconCacheRequests, m_queuedGuildIconIds, m_loadingGuildIconId,
          m_loadingGuildIconId2, m_pendingGuildIcons);
      m_avatarManager->loadNextGuildIcon(
          m_loadingGuildIconId, m_loadingGuildIconId2, m_pendingGuildIcons,
          m_queuedGuildIconIds);
      return;
    }
  }
}

void DiscordClient::selectGuild(const QString &guildId) {
  QString safeGuildId = guildId.trimmed();
  if (safeGuildId.isEmpty()) {
    return;
  }

  bool sameGuild = safeGuildId == m_selectedGuildId;

  if (m_store) {
    m_store->selectGuild(safeGuildId);
    syncGatewayMessageFilterStateToWorker();
  }
  scheduleDmChannelsCacheSave();
  // Browsing a server subscribes to it (as other clients do), so large servers
  // start sending messages and mentions. Sent once per server per session.
  if (m_gatewayWorker != 0) {
    QMetaObject::invokeMethod(m_gatewayWorker, "sendLazyRequest",
                              Qt::QueuedConnection, Q_ARG(QString, safeGuildId),
                              Q_ARG(QString, QString()));
  }
  if (!sameGuild || m_allGuildChannels.isEmpty()) {
    loadGuildChannels(safeGuildId);
  }
}

void DiscordClient::onGuildsLoaded(const QVariantList &guilds) {
  QVariantMap existingIconsByGuildId;
  QVariantMap existingUnreadByGuildId;
  QVariantMap existingMentionCountByGuildId;
  for (int i = 0; i < m_guilds.size(); ++i) {
    QVariantMap existingGuild = m_guilds.at(i).toMap();
    QString guildId = existingGuild.value("id").toString();
    QString icon = existingGuild.value("icon").toString();
    if (!guildId.isEmpty() && !icon.isEmpty()) {
      existingIconsByGuildId.insert(guildId, icon);
    }
    if (!guildId.isEmpty()) {
      existingUnreadByGuildId.insert(guildId,
                                     existingGuild.value("unread").toBool());
      existingMentionCountByGuildId.insert(
          guildId, existingGuild.value("mentionCount").toInt());
    }
  }

  if (m_bootstrapCacheLoaded) {
    m_guilds.clear();
    m_lastGuildId.clear();
    m_guildsHasMore = true;
    m_bootstrapCacheLoaded = false;
  }

  for (int i = 0; i < guilds.size(); ++i) {
    QVariantMap guild = guilds.at(i).toMap();
    QVariantMap item = m_itemMapper->guildToItem(guild);
    if (!item.value("id").toString().isEmpty()) {
      QString existingIcon =
          existingIconsByGuildId.value(item.value("id").toString()).toString();
      if (!existingIcon.isEmpty()) {
        item["icon"] = existingIcon;
      }
      if (existingUnreadByGuildId.contains(item.value("id").toString())) {
        item["unread"] =
            existingUnreadByGuildId.value(item.value("id").toString()).toBool();
      }
      if (existingMentionCountByGuildId.contains(item.value("id").toString())) {
        item["mentionCount"] =
            existingMentionCountByGuildId.value(item.value("id").toString())
                .toInt();
      }
      m_guilds.append(item);
      m_lastGuildId = item.value("id").toString();
    }
  }

  applyGuildBadges();

  if (guilds.size() >= kGuildPageSize && !m_lastGuildId.isEmpty()) {
    m_guildsHasMore = true;
    setStatusText("Loading servers...");
    if (m_networkWorker != 0) {
      QMetaObject::invokeMethod(m_networkWorker, "fetchGuilds",
                                Qt::QueuedConnection, Q_ARG(QString, m_token),
                                Q_ARG(int, kGuildPageSize),
                                Q_ARG(QString, m_lastGuildId));
    }
    return;
  }

  m_loadingGuilds = false;
  m_guildsHasMore = false;
  updateDataLoading();

  sortGuilds();
  syncGatewayOrderingStateToWorker();

  if (m_store) {
    m_store->setGuildFolders(m_guildFolders);
    m_store->setGuilds(m_guilds);
    scheduleGuildsCacheSave();
  }
  setStatusText("Connected");
  if (!m_loadingDmChannels && m_token.trimmed().isEmpty() == false) {
    m_lastDmChannelId.clear();
    m_dmChannelsHasMore = true;
    m_loadingDmChannels = true;
    updateDataLoading();
    setStatusText("Loading DMs...");
    if (m_networkWorker != 0) {
      QMetaObject::invokeMethod(m_networkWorker, "fetchDmChannels",
                                Qt::QueuedConnection, Q_ARG(QString, m_token),
                                Q_ARG(int, kPageSize),
                                Q_ARG(QString, QString()));
    }
  }
}

bool DiscordClient::applyGuildOrderFromGatewayPayload(
    const QVariantMap &payload) {
  return m_sortUtils->applyGuildOrderFromGatewayPayload(
      m_guilds, m_orderedGuildIds, payload);
}

void DiscordClient::sortGuilds() {
  m_sortUtils->applyGuildOrder(m_guilds, m_orderedGuildIds);
}

int DiscordClient::guildMentionCount(const QString &guildId) const {
  QString safeGuildId = guildId.trimmed();
  for (int i = 0; i < m_guilds.size(); ++i) {
    QVariantMap guild = m_guilds.at(i).toMap();
    if (guild.value("id").toString() == safeGuildId) {
      return guild.value("mentionCount").toInt();
    }
  }
  return 0;
}

void DiscordClient::updateGuildMentionCount(const QString &guildId,
                                            int mentionCount) {
  QString safeGuildId = guildId.trimmed();
  if (safeGuildId.isEmpty()) {
    return;
  }

  for (int i = 0; i < m_guilds.size(); ++i) {
    QVariantMap guild = m_guilds.at(i).toMap();
    if (guild.value("id").toString() == safeGuildId) {
      guild["mentionCount"] = mentionCount < 0 ? 0 : mentionCount;
      m_guilds.replace(i, guild);
      syncStateToNetworkWorker();
      // Push the updated list to m_store too: setGuilds() otherwise only runs on the
      // initial load, so badge/mention changes never reached the sidebar in QML.
      if (m_store) {
        m_store->setGuilds(m_guilds);
      }
      return;
    }
  }
  // Diagnostic logging: this function silently does nothing if guildId is not in m_guilds.
  qDebug() << "[discord-chat] updateGuildMentionCount: guild" << safeGuildId
           << "not found in m_guilds (size=" << m_guilds.size() << ")";
}

void DiscordClient::updateGuildUnread(const QString &guildId, bool unread) {
  QString safeGuildId = guildId.trimmed();
  if (safeGuildId.isEmpty()) {
    return;
  }

  for (int i = 0; i < m_guilds.size(); ++i) {
    QVariantMap guild = m_guilds.at(i).toMap();
    if (guild.value("id").toString() == safeGuildId) {
      guild["unread"] = unread;
      m_guilds.replace(i, guild);
      syncStateToNetworkWorker();
      // Same missing propagation to AppStore/QML as in updateGuildMentionCount() above; same fix.
      if (m_store) {
        m_store->setGuilds(m_guilds);
      }
      return;
    }
  }
  // Diagnostic logging (see updateGuildMentionCount() above).
  qDebug() << "[discord-chat] updateGuildUnread: guild" << safeGuildId
           << "not found in m_guilds (size=" << m_guilds.size() << ")";
}

namespace {
bool isNewerId(const QString &left, const QString &right) {
  return left.toULongLong() > right.toULongLong();
}

// Text, announcement and threads. Voice/forum read states work differently and
// would leave a server marked unread with nothing to open.
bool countsForBadge(int channelType) {
  return channelType == 0 || channelType == 5 ||
         (channelType >= 10 && channelType <= 12);
}
} // namespace

// READY carries the account's read state, so unread marks and mention counts come
// from comparing it with each channel's last_message_id: no history is fetched.
void DiscordClient::applyReadState(const QVariantMap &ready) {
  if (!m_store || !ready.contains("read_state")) {
    return;
  }

  QHash<QString, QVariantMap> readStates;
  QVariantList entries = ready.value("read_state").toList();
  for (int i = 0; i < entries.size(); ++i) {
    QVariantMap entry = entries.at(i).toMap();
    // read_state_type 0 (or absent) = channel.
    if (entry.value("read_state_type").toInt() == 0) {
      readStates.insert(entry.value("id").toString(), entry);
    }
  }

  QSet<QString> mutedIds;
  QVariantList settings = ready.value("user_guild_settings").toList();
  for (int i = 0; i < settings.size(); ++i) {
    QVariantMap guildSettings = settings.at(i).toMap();
    if (guildSettings.value("muted").toBool()) {
      mutedIds.insert(guildSettings.value("guild_id").toString());
    }
    QVariantList overrides = guildSettings.value("channel_overrides").toList();
    for (int j = 0; j < overrides.size(); ++j) {
      QVariantMap channelOverride = overrides.at(j).toMap();
      if (channelOverride.value("muted").toBool()) {
        mutedIds.insert(channelOverride.value("channel_id").toString());
      }
    }
  }
  m_store->resetBadges(mutedIds);

  QString currentUserId = m_store->currentUserId();
  QVariantList guilds = ready.value("guilds").toList();
  QVariantList mergedMembers = ready.value("merged_members").toList();
  for (int i = 0; i < guilds.size(); ++i) {
    QVariantMap guild = guilds.at(i).toMap();
    QString guildId = guild.value("id").toString();

    // Our own roles, needed for role pings and channel visibility.
    if (i < mergedMembers.size()) {
      QVariantList members = mergedMembers.at(i).toList();
      for (int j = 0; j < members.size(); ++j) {
        QVariantMap member = members.at(j).toMap();
        QString userId = member.value("user_id").toString();
        if (userId.isEmpty()) {
          userId = member.value("user").toMap().value("id").toString();
        }
        if (userId == currentUserId) {
          m_store->setCurrentUserRoleIdsForGuild(
              guildId, member.value("roles").toStringList());
        }
      }
    }

    QVariantList roles = m_store->guildRolesForGuild(guildId);
    QStringList myRoles = m_store->currentUserRoleIdsForGuild(guildId);
    QVariantList channels = guild.value("channels").toList();
    QHash<QString, QVariantMap> channelsById;
    for (int j = 0; j < channels.size(); ++j) {
      QVariantMap channel = channels.at(j).toMap();
      channelsById.insert(channel.value("id").toString(), channel);
    }
    channels += guild.value("threads").toList();

    for (int j = 0; j < channels.size(); ++j) {
      QVariantMap channel = channels.at(j).toMap();
      QString id = channel.value("id").toString();
      if (!readStates.contains(id) ||
          !countsForBadge(channel.value("type").toInt())) {
        continue;
      }
      QVariantMap state = readStates.value(id);
      QString lastRead = state.value("last_message_id").toString();
      m_store->setLastRead(id, lastRead);

      int mentions = state.value("mention_count").toInt();
      bool unread =
          isNewerId(channel.value("last_message_id").toString(), lastRead);
      if (!unread && mentions <= 0) {
        continue;
      }

      QString parentId = channel.value("parent_id").toString();
      if (mentions <= 0 &&
          (mutedIds.contains(guildId) || mutedIds.contains(id) ||
           mutedIds.contains(parentId))) {
        continue;
      }
      // A thread is as visible as its parent channel.
      QVariantMap visibilitySource = channel.value("type").toInt() >= 10
                                         ? channelsById.value(parentId)
                                         : channel;
      if (!PermissionUtils::canViewChannel(
              guildId, currentUserId, roles, myRoles,
              visibilitySource.value("permission_overwrites").toList())) {
        continue;
      }
      m_store->markChannelBadge(id, guildId, mentions);
    }
  }

  applyGuildBadges();
  recomputeAccessibleGuildChannels(m_selectedGuildId);
}

// PASSIVE_UPDATE_V1/V2 and CHANNEL_UNREAD_UPDATE: large servers report new
// last_message_ids this way instead of sending every message.
void DiscordClient::applyUnreadUpdate(const QVariantMap &payload) {
  if (!m_store) {
    return;
  }
  QString guildId = payload.value("guild_id").toString();
  QVariantList channels = payload.value("updated_channels").toList();
  channels += payload.value("channel_unread_updates").toList();
  channels += payload.value("channels").toList();

  bool changed = false;
  for (int i = 0; i < channels.size(); ++i) {
    QVariantMap channel = channels.at(i).toMap();
    QString id = channel.value("id").toString();
    QString lastRead = m_store->lastRead(id);
    if (lastRead.isEmpty() || m_store->selectedChannelId() == id ||
        m_store->isChannelMuted(id) || m_store->isChannelMuted(guildId) ||
        !isNewerId(channel.value("last_message_id").toString(), lastRead) ||
        m_store->isChannelMarkedUnread(id)) {
      continue;
    }
    m_store->markChannelBadge(id, guildId, 0);
    applyChannelBadge(id);
    changed = true;
  }
  if (changed) {
    applyGuildBadges();
    m_store->setGuildChannels(m_visibleGuildChannels);
  }
}

// Read on this or another device.
void DiscordClient::applyMessageAck(const QVariantMap &payload) {
  if (!m_store) {
    return;
  }
  QString channelId = payload.value("channel_id").toString();
  m_store->setLastRead(channelId, payload.value("message_id").toString());
  if (payload.value("mention_count").toInt() == 0 &&
      m_store->isChannelMarkedUnread(channelId)) {
    clearChannelUnreadStateAndRecomputeGuildBadge(channelId, true);
  }
}

void DiscordClient::applyChannelBadge(const QString &channelId) {
  if (!m_store) {
    return;
  }
  updateGuildChannelUnread(channelId, m_store->isChannelMarkedUnread(channelId));
  updateGuildChannelMentionCount(channelId,
                                 m_store->channelMentionCount(channelId));
}

// Server list white bar and red count, derived from the unread channels only.
void DiscordClient::applyGuildBadges() {
  if (!m_store) {
    return;
  }
  QHash<QString, int> totals = m_store->guildMentionTotals();
  bool changed = false;
  for (int i = 0; i < m_guilds.size(); ++i) {
    QVariantMap guild = m_guilds.at(i).toMap();
    QString id = guild.value("id").toString();
    bool unread = totals.contains(id);
    int mentions = totals.value(id);
    if (guild.value("unread").toBool() != unread ||
        guild.value("mentionCount").toInt() != mentions) {
      guild["unread"] = unread;
      guild["mentionCount"] = mentions;
      m_guilds.replace(i, guild);
      changed = true;
    }
  }
  if (changed) {
    syncStateToNetworkWorker();
    m_store->setGuilds(m_guilds);
    scheduleGuildsCacheSave();
  }
}
