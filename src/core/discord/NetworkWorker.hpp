#ifndef NetworkWorker_HPP_
#define NetworkWorker_HPP_

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "RestClient.hpp"

class DiscordNetworkWorker : public QObject {
  Q_OBJECT

public:
  explicit DiscordNetworkWorker(QObject *parent = 0);
  virtual ~DiscordNetworkWorker();

public Q_SLOTS:
  void loginWithToken(const QString &token);
  void loginWithPassword(const QString &email, const QString &password);
  void submitMfaCode(const QString &ticket, const QString &loginInstanceId,
                     const QString &code);
  void submitCaptchaKey(const QString &captchaKey);
  void fetchGuilds(const QString &token, int limit, const QString &afterId);
  void fetchDmChannels(const QString &token, int limit, const QString &afterId);
  void fetchGuildChannels(const QString &token, const QString &guildId,
                          int limit, const QString &afterId);
  void fetchSelfGuildMember(const QString &token, const QString &guildId,
                            const QString &userId);
  void fetchActiveThreads(const QString &token, const QString &channelId);
  void fetchThreadSearch(const QString &token, const QString &channelId,
                         int offset, const QString &sortBy);
  void fetchArchivedThreads(const QString &token, const QString &channelId,
                            const QString &beforeCursor);
  void fetchChannelMessages(const QString &token, const QString &channelId,
                            int limit, const QString &beforeMessageId);
  void fetchChannelSearch(const QString &token, const QString &guildId,
                          const QString &channelId, const QString &query,
                          int offset);
  void fetchChannelPins(const QString &token, const QString &channelId,
                        const QString &beforePinnedAt);
  void fetchChannelHistory(const QString &token, const QString &channelId,
                           const QString &cursor);
  void fetchChannelInfo(const QString &token, const QString &channelId);
  void sendChannelMessage(const QString &token, const QString &channelId,
                          const QString &content, const QString &nonce,
                          const QString &replyMessageId,
                          const QStringList &attachmentPaths);
  void editChannelMessage(const QString &token, const QString &channelId,
                          const QString &messageId, const QString &content);
  void sendTyping(const QString &token, const QString &channelId);
  void ackMessage(const QString &token, const QString &channelId,
                  const QString &messageId);
  void deleteChannelMessage(const QString &token, const QString &channelId,
                            const QString &messageId);
  void downloadAvatar(const QString &userId, const QString &avatarHash,
                      const QString &outputPath);
  void downloadAvatar2(const QString &userId, const QString &avatarHash,
                       const QString &outputPath);
  void downloadGuildIcon(const QString &guildId, const QString &iconHash,
                         const QString &outputPath);
  void downloadGuildIcon2(const QString &guildId, const QString &iconHash,
                          const QString &outputPath);
  void cancelAll();

Q_SIGNALS:
  void loginSucceeded(const QVariantMap &user, const QString &token);
  void loginFailed(const QString &message);
  void mfaRequired(const QString &ticket, const QString &loginInstanceId);
  void captchaRequired(const QString &requestKind, const QString &sitekey,
                       const QString &rqdata, const QString &rqtoken);
  void guildsLoaded(const QVariantList &guilds);
  void dmChannelsLoaded(const QVariantList &channels);
  void guildChannelsLoaded(const QString &guildId,
                           const QVariantList &channels);
  void selfGuildMemberLoaded(const QString &guildId,
                             const QStringList &roleIds);
  void activeThreadsLoaded(const QString &channelId,
                           const QVariantList &threads);
  void archivedThreadsLoaded(const QString &channelId,
                             const QVariantList &threads, bool hasMore);
  void threadSearchLoaded(const QString &channelId, const QVariantList &threads,
                          bool hasMore, int offset, const QString &sortBy,
                          int totalResults);
  void channelMessagesLoaded(const QString &channelId,
                             const QString &beforeMessageId,
                             const QVariantList &messages);
  void channelSearchLoaded(const QString &channelId, const QString &query,
                           int offset, const QVariantList &messages,
                           int totalResults);
  void channelPinsLoaded(const QString &channelId,
                         const QString &beforePinnedAt,
                         const QVariantList &items, bool hasMore);
  void channelHistoryLoaded(const QString &channelId, const QString &cursor,
                            const QVariantList &messages);
  void channelInfoLoaded(const QString &channelId, const QString &guildId,
                         const QString &channelName);
  void channelInfoLoadFailed(const QString &channelId, const QString &message);
  void channelMessageSent(const QString &channelId, const QString &nonce,
                          const QVariantMap &message);
  void channelMessageEdited(const QString &channelId,
                            const QVariantMap &message);
  void channelMessageDeleted(const QString &channelId,
                             const QString &messageId);
  void chatRequestFailed(const QString &operation, const QString &channelId,
                         const QString &nonce, const QString &message);
  void requestFailed(const QString &message);
  void avatarDownloaded(const QString &userId, const QString &localPath);
  void avatarDownloadFailed(const QString &userId, const QString &message);
  void guildIconDownloaded(const QString &guildId, const QString &localPath);
  void guildIconDownloadFailed(const QString &guildId, const QString &message);
  void cancelAllFinished();

private:
  DiscordRestClient m_loginClient;
  DiscordRestClient m_dataClient;
  DiscordRestClient m_chatReadClient;
  DiscordRestClient m_chatWriteClient;
  DiscordRestClient m_avatarClient;
  DiscordRestClient m_avatarClient2;
  DiscordRestClient m_guildIconClient;
  DiscordRestClient m_guildIconClient2;
};

#endif /* NetworkWorker_HPP_ */
