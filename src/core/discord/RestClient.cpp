#include "RestClient.hpp"

#include "JsonParser.hpp"

#include <QByteArray>
#include <QDateTime>
#include <QDebug>
#include <QSettings>
#include <QTimer>
#include <QUrl>

extern "C" {
#include "mongoose.h"
#include "TlsTrust.hpp"
}

#include <string.h>

namespace {
const char *kDiscordApiHost = "discord.com";
const char *kDiscordApiUrl = "https://discord.com";
const char *kDiscordApiSettingsKey = "discord/apiUrl";
const char *kDiscordCdnSettingsKey = "discord/cdnUrl";
const char *kOfficialApiBaseUrl = "https://discord.com/api/v9/";
const char *kOfficialCdnBaseUrl = "https://cdn.discordapp.com/";
const int kPollIntervalMs = 10;
const int kRequestTimeoutTicks = 600;
const int kKeepAliveIdleTimeoutTicks = 300;

// The first REST request after a fresh start often times out (likely a cold
// network stack), so retry once transparently before surfacing "Discord REST
// timeout". Only this timeout path retries; other errors fail immediately.
const int kMaxTimeoutRetries = 1;

// Minimum gap between two message POSTs. A human cannot send faster than this, and
// bursts of identical-looking sends are what Discord's DM spam checks react to.
const int kMinSendIntervalMs = 1000;
// A 429 is a rejection (nothing was posted), so re-sending is safe: do it at most
// this many times, and only when Discord asks for a short wait. Longer waits are
// shown to the user instead of being hammered.
const int kMaxRateLimitRetries = 2;
const int kMaxAutoRetryAfterMs = 30000;

// Mongoose's default 3s DNS timeout is too short on mobile/BB10 Wi-Fi and fails
// mid-use (e.g. while typing the MFA code); raised for slower networks.
const int kDnsTimeoutMs = 10000;

QByteArray httpBodyToBytes(const struct mg_http_message *message) {
  return QByteArray(message->body.buf, static_cast<int>(message->body.len));
}

bool responseAllowsKeepAlive(struct mg_http_message *message) {
  struct mg_str closeValue = mg_str("close");
  struct mg_str *connection = mg_http_get_header(message, "Connection");
  return connection == NULL || mg_strcasecmp(*connection, closeValue) != 0;
}

QString restErrorMessage(int status) {
  switch (status) {
  case 401:
  case 403:
    return "Invalid Discord token";
  case 429:
    return "Discord REST rate limited";
  case 0:
    return "Discord REST response is invalid";
  default:
    return QString("Discord REST error %1").arg(status);
  }
}

QString avatarErrorMessage(int status) {
  if (status == 0) {
    return "Discord avatar response is invalid";
  }

  return QString("Discord avatar error %1").arg(status);
}

QString dataErrorMessage(const QString &name, int status) {
  if (status == 401 || status == 403) {
    return "Invalid Discord token";
  }

  if (status == 429) {
    return "Discord REST rate limited";
  }

  return QString("Discord %1 error %2").arg(name).arg(status);
}

QString authErrorMessage(int status, const QVariantMap &parsedBody,
                         const QString &fallback) {
  QString message = parsedBody.value("message").toString().trimmed();
  if (!message.isEmpty()) {
    return message;
  }

  // The captcha-required response has no top-level "message" (it uses
  // "captcha_key"/"captcha_sitekey"), so check it explicitly instead of falling
  // through to a generic error such as "Invalid verification code".
  if (parsedBody.contains("captcha_key") ||
      parsedBody.contains("captcha_sitekey")) {
    return "Discord is requiring a CAPTCHA before this request can "
           "succeed. This can't currently be solved from this app; try "
           "logging in from the official Discord app/website first, then "
           "retry here, or use a token obtained that way.";
  }

  if (status == 429) {
    return "Discord REST rate limited";
  }

  if (!fallback.isEmpty()) {
    return fallback;
  }

  return restErrorMessage(status);
}

} // namespace

DiscordRestClient::DiscordRestClient(QObject *parent)
    : QObject(parent), m_connection(NULL), m_timerId(0), m_pollTicks(0),
      m_idleTicks(0), m_timeoutRetriesLeft(kMaxTimeoutRetries),
      m_requestType(NoRequest), m_awaitingFingerprint(false),
      m_hasPendingCaptchaRequest(false), m_isProcessing(false),
      m_requestSent(false), m_finished(true), m_nextSendAllowedMs(0),
      m_sendDelayScheduled(false), m_rateLimitRetriesLeft(kMaxRateLimitRetries) {
  m_mgr = new mg_mgr;
  mg_mgr_init(m_mgr);
  m_mgr->dnstimeout = kDnsTimeoutMs;
  mg_log_set(MG_LL_NONE);
}

DiscordRestClient::~DiscordRestClient() {
  cancel();
  mg_mgr_free(m_mgr);
  delete m_mgr;
}

void DiscordRestClient::cancel() {
  m_requestQueue.clear();
  if (m_connection != NULL) {
    m_connection->fn_data = NULL;
    if (!m_connection->is_closing) {
      m_connection->is_closing = 1;
    }
  }
  m_connection = NULL;
  m_requestType = NoRequest;
  m_requestSent = false;
  m_finished = true;
  m_pollTicks = 0;
  m_idleTicks = 0;
  m_requestPath.clear();
  m_requestMethod.clear();
  m_requestBody.clear();
  m_guildId.clear();
  m_channelId.clear();
  m_messageId.clear();
  m_beforeMessageId.clear();
  m_threadOffset = 0;
  m_threadSortBy.clear();
  m_nonce.clear();
  m_avatarUserId.clear();
  m_avatarHash.clear();
  m_iconGuildId.clear();
  m_iconHash.clear();
  m_outputPath.clear();
  m_loginEmail.clear();
  // Secure-wipe: the password may live until finishRequest()/cancel(), so clear its backing memory.
  m_loginPassword.fill(QLatin1Char('0'));
  m_loginPassword.clear();
  m_mfaTicket.clear();
  m_mfaLoginInstanceId.clear();
  m_mfaCode.clear();
  m_fingerprint.clear();
  m_awaitingFingerprint = false;
  m_captchaKey.clear();
  m_pendingCaptchaRequest = RestRequest();
  m_hasPendingCaptchaRequest = false;
  m_isProcessing = false;
  m_connectionUrl.clear();
  stopTimerIfIdle();
}

void DiscordRestClient::timerEvent(QTimerEvent *event) {
  Q_UNUSED(event);

  if (m_connection == NULL) {
    stopTimerIfIdle();
    return;
  }

  mg_mgr_poll(m_mgr, 0);

  if (m_connection != NULL && m_finished) {
    ++m_idleTicks;
    if (m_idleTicks > kKeepAliveIdleTimeoutTicks) {
      m_connection->fn_data = NULL;
      if (!m_connection->is_closing) {
        m_connection->is_closing = 1;
      }
      m_connection = NULL;
      stopTimerIfIdle();
    }
  } else if (m_connection != NULL && !m_finished) {
    ++m_pollTicks;
    if (m_pollTicks > kRequestTimeoutTicks) {
      // The connection hung, most likely because the far end closed the idle keep-alive
      // socket. Mark it closing and forget it so the next request opens a fresh
      // connection instead of hanging again.
      if (!m_connection->is_closing) {
        m_connection->is_closing = 1;
      }
      m_connection->fn_data = NULL;
      m_connection = NULL;
      m_connectionUrl.clear();

      // A message POST that was already written to the socket may have reached
      // Discord even though the response was lost (typical with a dead keep-alive
      // socket). Re-sending it would post a duplicate, which looks like spam in DMs,
      // so only retry sends that never left the device; otherwise surface the error
      // and let the user resend explicitly.
      bool sendAlreadyTransmitted =
          m_requestSent && (m_requestType == SendMessageRequest ||
                            m_requestType == UploadMessageRequest);
      if (m_timeoutRetriesLeft > 0 && !sendAlreadyTransmitted) {
        // Retry the same request. Build it from the m_request*/m_login*/m_mfa* fields
        // before finishRequest(), which clears them (including wiping m_loginPassword).
        --m_timeoutRetriesLeft;
        qDebug() << "[discord-rest] request timed out, retrying"
                 << "(retries left after this:" << m_timeoutRetriesLeft << ")";
        requeueCurrentRequestForRetry();
        finishRequest(/*keepConnectionAlive=*/false);
        processNextRequest();
        return;
      }

      // Route the timeout to the right failure channel. Sends/edits/deletes must reach
      // the chat UI (so the pending message is marked failed, not left spinning), and
      // data requests must not be reported as a login failure.
      if (m_requestType == LoginRequest || m_requestType == PasswordLoginRequest ||
          m_requestType == MfaTotpRequest) {
        failWithMessage("Discord REST timeout");
      } else if (m_requestType == ChannelMessagesRequest ||
                 m_requestType == ChannelPinsRequest ||
                 m_requestType == ChannelSearchRequest ||
                 m_requestType == ChannelHistoryRequest ||
                 m_requestType == SendMessageRequest ||
                 m_requestType == UploadMessageRequest ||
                 m_requestType == EditMessageRequest ||
                 m_requestType == DeleteMessageRequest) {
        failChatRequest("Discord REST timeout");
      } else {
        failDataRequest("Discord REST timeout");
      }
    }
  } else {
    stopTimerIfIdle();
  }
}

void DiscordRestClient::eventHandler(struct mg_connection *connection,
                                     int event, void *eventData) {
  DiscordRestClient *client =
      static_cast<DiscordRestClient *>(connection->fn_data);
  if (client != NULL) {
    client->handleEvent(connection, event, eventData);
  }
}

void DiscordRestClient::resumeQueue() {
  m_sendDelayScheduled = false;
  processNextRequest();
}

void DiscordRestClient::enqueueRequest(const RestRequest &request) {
  // Reset the retry budget only here, the one place a genuinely new request enters
  // the queue. Resetting in processNextRequest()/finishRequest() would make the
  // retry loop infinite.
  m_timeoutRetriesLeft = kMaxTimeoutRetries;
  m_rateLimitRetriesLeft = kMaxRateLimitRetries;
  m_requestQueue.append(request);
  processNextRequest();
}

QString DiscordRestClient::apiBaseUrl() const {
  QSettings settings;
  QString url = settings.value(kDiscordApiSettingsKey, kOfficialApiBaseUrl)
                    .toString()
                    .trimmed();
  return url.isEmpty() ? QString::fromLatin1(kOfficialApiBaseUrl) : url;
}

QString DiscordRestClient::cdnBaseUrl() const {
  QSettings settings;
  QString url = settings.value(kDiscordCdnSettingsKey, kOfficialCdnBaseUrl)
                    .toString()
                    .trimmed();
  return url.isEmpty() ? QString::fromLatin1(kOfficialCdnBaseUrl) : url;
}

QString DiscordRestClient::connectionUrl(const QString &url) const {
  QUrl parsed(url);
  if (!parsed.isValid() || parsed.scheme().isEmpty() ||
      parsed.host().isEmpty()) {
    return QString::fromLatin1(kDiscordApiUrl);
  }

  QString result = parsed.scheme() + "://" + parsed.host();
  if (parsed.port() > 0) {
    result += QString(":%1").arg(parsed.port());
  }
  return result;
}

QString DiscordRestClient::hostHeader(const QString &url) const {
  QUrl parsed(url);
  if (!parsed.isValid() || parsed.host().isEmpty()) {
    return QString::fromLatin1(kDiscordApiHost);
  }

  QString host = parsed.host();
  if (parsed.port() > 0) {
    host += QString(":%1").arg(parsed.port());
  }
  return host;
}

QString DiscordRestClient::apiRequestPath(const QString &requestPath) const {
  QUrl parsed(apiBaseUrl());
  QString basePath = parsed.path();
  if (basePath.endsWith('/')) {
    basePath.chop(1);
  }
  if (basePath.isEmpty()) {
    basePath = "/api/v9";
  }

  QString path = requestPath;
  if (path.startsWith("/api/v9")) {
    path = path.mid(QString("/api/v9").length());
  }
  if (!path.startsWith('/')) {
    path.prepend('/');
  }
  return basePath + path;
}

QString DiscordRestClient::cdnRequestPath(const QString &requestPath) const {
  QUrl parsed(cdnBaseUrl());
  QString basePath = parsed.path();
  if (basePath.endsWith('/')) {
    basePath.chop(1);
  }

  QString path = requestPath;
  if (!path.startsWith('/')) {
    path.prepend('/');
  }
  return basePath + path;
}

void DiscordRestClient::processNextRequest() {
  if (m_isProcessing || m_requestQueue.isEmpty()) {
    return;
  }

  // Pace message sends: if the next request is a send that would go out too soon after
  // the previous one (or Discord asked us to wait after a 429), hold the queue and
  // resume from a timer.
  bool nextIsSend = m_requestQueue.first().type == SendMessageRequest ||
                    m_requestQueue.first().type == UploadMessageRequest;
  if (nextIsSend) {
    qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (nowMs < m_nextSendAllowedMs) {
      if (!m_sendDelayScheduled) {
        m_sendDelayScheduled = true;
        QTimer::singleShot(static_cast<int>(m_nextSendAllowedMs - nowMs) + 1,
                           this, SLOT(resumeQueue()));
      }
      return;
    }
    m_nextSendAllowedMs = nowMs + kMinSendIntervalMs;
  }

  RestRequest restRequest = m_requestQueue.takeFirst();
  QString url = connectionUrl((restRequest.type == AvatarRequest ||
                               restRequest.type == GuildIconRequest)
                                  ? cdnBaseUrl()
                                  : apiBaseUrl());
  bool reuseConnection = m_connection != NULL && !m_connection->is_closing &&
                         m_connectionUrl == url;
  if (m_connection != NULL && !reuseConnection) {
    m_connection->fn_data = NULL;
    if (!m_connection->is_closing) {
      m_connection->is_closing = 1;
    }
    m_connection = NULL;
    m_connectionUrl.clear();
  }
  m_isProcessing = true;
  m_requestType = restRequest.type;
  m_token = restRequest.token;
  m_requestPath = restRequest.requestPath;
  m_requestMethod = restRequest.requestMethod;
  m_requestBody = restRequest.requestBody;
  if (m_requestType == AckRequest) {
    // Built here, not when queued, so it carries the token of the ack before it.
    m_requestBody = m_lastAckToken.isEmpty()
                        ? QByteArray("{\"token\":null}")
                        : QByteArray("{\"token\":\"") + m_lastAckToken.toUtf8() +
                              QByteArray("\"}");
  }
  m_contentType = restRequest.contentType;
  m_guildId = restRequest.guildId;
  m_channelId = restRequest.channelId;
  m_messageId = restRequest.messageId;
  m_beforeMessageId = restRequest.beforeMessageId;
  m_threadOffset = restRequest.threadOffset;
  m_threadSortBy = restRequest.threadSortBy;
  m_nonce = restRequest.nonce;
  m_avatarUserId = restRequest.avatarUserId;
  m_avatarHash = restRequest.avatarHash;
  m_iconGuildId = restRequest.iconGuildId;
  m_iconHash = restRequest.iconHash;
  m_outputPath = restRequest.outputPath;
  m_loginEmail = restRequest.loginEmail;
  m_loginPassword = restRequest.loginPassword;
  m_mfaTicket = restRequest.mfaTicket;
  m_mfaLoginInstanceId = restRequest.mfaLoginInstanceId;
  m_mfaCode = restRequest.mfaCode;
  m_captchaKey = restRequest.captchaKey;
  m_requestSent = false;
  m_finished = false;
  m_pollTicks = 0;
  m_idleTicks = 0;

  if (reuseConnection) {
    sendCurrentRequest(m_connection);
    startTimerIfNeeded();
    return;
  }

  QByteArray urlBytes = url.toUtf8();
  m_connection = mg_http_connect(m_mgr, urlBytes.constData(),
                                 DiscordRestClient::eventHandler, this);
  if (m_connection != NULL) {
    m_connectionUrl = url;
  }

  if (m_connection == NULL) {
    QString message;
    if (m_requestType == LoginRequest) {
      message = "Could not create Discord REST connection";
    } else if (m_requestType == PasswordLoginRequest ||
               m_requestType == MfaTotpRequest) {
      message = "Could not create Discord login connection";
    } else if (m_requestType == GuildsRequest) {
      message = "Could not create Discord guilds connection";
    } else if (m_requestType == DmChannelsRequest) {
      message = "Could not create Discord DM connection";
    } else if (m_requestType == GuildChannelsRequest) {
      message = "Could not create Discord channel connection";
    } else if (m_requestType == SelfGuildMemberRequest) {
      message = "Could not create Discord member connection";
    } else if (m_requestType == ActiveThreadsRequest) {
      message = "Could not create Discord threads connection";
    } else if (m_requestType == ArchivedThreadsRequest) {
      message = "Could not create Discord archived threads connection";
    } else if (m_requestType == ThreadSearchRequest) {
      message = "Could not create Discord thread search connection";
    } else if (m_requestType == ChannelMessagesRequest) {
      message = "Could not create Discord messages connection";
    } else if (m_requestType == ChannelInfoRequest) {
      message = "Could not create Discord channel info connection";
    } else if (m_requestType == SendMessageRequest ||
               m_requestType == UploadMessageRequest) {
      message = "Could not create Discord send connection";
    } else if (m_requestType == EditMessageRequest) {
      message = "Could not create Discord edit connection";
    } else if (m_requestType == DeleteMessageRequest) {
      message = "Could not create Discord delete connection";
    } else if (m_requestType == AvatarRequest) {
      message = "Could not create Discord avatar connection";
    } else if (m_requestType == GuildIconRequest) {
      message = "Could not create Discord icon connection";
    } else {
      message = "Could not create Discord REST connection";
    }

    if (m_requestType == LoginRequest || m_requestType == PasswordLoginRequest ||
        m_requestType == MfaTotpRequest) {
      failWithMessage(message);
    } else if (m_requestType == ChannelMessagesRequest ||
               m_requestType == ChannelPinsRequest ||
               m_requestType == ChannelSearchRequest ||
               m_requestType == ChannelHistoryRequest ||
               m_requestType == SendMessageRequest ||
               m_requestType == UploadMessageRequest ||
               m_requestType == EditMessageRequest ||
               m_requestType == DeleteMessageRequest) {
      failChatRequest(message);
    } else if (m_requestType == AvatarRequest) {
      QString avatarUserId = m_avatarUserId;
      finishRequest();
      emit avatarDownloadFailed(avatarUserId, message);
      processNextRequest();
    } else if (m_requestType == GuildIconRequest) {
      QString guildId = m_iconGuildId;
      finishRequest();
      emit guildIconDownloadFailed(guildId, message);
      processNextRequest();
    } else if (m_requestType == ChannelInfoRequest) {
      QString channelId = m_channelId;
      finishRequest();
      emit channelInfoLoadFailed(channelId, message);
      processNextRequest();
    } else {
      failDataRequest(message);
    }
    return;
  }

  startTimerIfNeeded();
}

void DiscordRestClient::sendCurrentRequest(struct mg_connection *connection) {
  if (m_requestType == AvatarRequest) {
    sendAvatarRequest(connection);
  } else if (m_requestType == GuildIconRequest) {
    sendGuildIconRequest(connection);
  } else if (m_requestType == LoginRequest) {
    sendGetMeRequest(connection);
  } else if (m_requestType == PasswordLoginRequest) {
    if (m_fingerprint.isEmpty() && !m_awaitingFingerprint) {
      sendFingerprintRequest(connection);
    } else {
      sendPasswordLoginRequest(connection);
    }
  } else if (m_requestType == MfaTotpRequest) {
    sendMfaTotpRequest(connection);
  } else {
    sendApiRequest(connection);
  }
}

void DiscordRestClient::handleEvent(struct mg_connection *connection, int event,
                                    void *eventData) {
  switch (event) {
  case MG_EV_CONNECT:
    if (connection->is_tls) {
      struct mg_tls_opts opts;
      memset(&opts, 0, sizeof(opts));
      QByteArray tlsHost = hostHeader((m_requestType == AvatarRequest ||
                                       m_requestType == GuildIconRequest)
                                          ? cdnBaseUrl()
                                          : apiBaseUrl())
                               .toUtf8();
      opts.name = mg_str(tlsHost.constData());
      TlsTrust::apply(&opts);
      mg_tls_init(connection, &opts);
    }
    break;

  case MG_EV_HTTP_HDRS:
    break;

  case MG_EV_TLS_HS:
    sendCurrentRequest(connection);
    break;

  case MG_EV_HTTP_MSG: {
    struct mg_http_message *message =
        static_cast<struct mg_http_message *>(eventData);
    int status = mg_http_status(message);
    QByteArray body = httpBodyToBytes(message);
    bool keepConnectionAlive = responseAllowsKeepAlive(message);

    if (m_requestType == TypingRequest) {
      // Best effort: whatever the answer (204, 429, error), nothing to report.
      finishRequest(keepConnectionAlive);
      processNextRequest();
      break;
    }

    if (m_requestType == AckRequest) {
      // Best effort too. A 200 carries {"token": "..."}: the official client sends it back
      // with the next ack, so keep it (cleared on any other answer).
      if (status == 200) {
        m_lastAckToken = DiscordJsonParser::extractStringField(body, "token");
      } else {
        m_lastAckToken.clear();
      }
      finishRequest(keepConnectionAlive);
      processNextRequest();
      break;
    }

    if (m_requestType == AvatarRequest || m_requestType == GuildIconRequest) {
      qDebug() << "[discord-rest] avatar status" << status;
      if (status == 200) {
        QByteArray outputPathBytes = m_outputPath.toUtf8();
        if (!mg_file_write(&mg_fs_posix, outputPathBytes.constData(),
                           body.constData(),
                           static_cast<size_t>(body.size()))) {
          QString outputPath = m_outputPath;
          QString avatarUserId = m_avatarUserId;
          QString guildId = m_iconGuildId;
          bool isGuildIcon = m_requestType == GuildIconRequest;
          finishRequest(keepConnectionAlive);
          if (isGuildIcon) {
            emit guildIconDownloadFailed(
                guildId, QString("Could not save icon: %1").arg(outputPath));
          } else {
            emit avatarDownloadFailed(
                avatarUserId,
                QString("Could not save avatar: %1").arg(outputPath));
          }
          processNextRequest();
          break;
        }

        QString outputPath = m_outputPath;
        QString avatarUserId = m_avatarUserId;
        QString guildId = m_iconGuildId;
        bool isGuildIcon = m_requestType == GuildIconRequest;
        finishRequest(keepConnectionAlive);
        if (isGuildIcon) {
          emit guildIconDownloaded(guildId, outputPath);
        } else {
          emit avatarDownloaded(avatarUserId, outputPath);
        }
        processNextRequest();
        break;
      }

      QString errorMessage = avatarErrorMessage(status);
      QString avatarUserId = m_avatarUserId;
      QString guildId = m_iconGuildId;
      bool isGuildIcon = m_requestType == GuildIconRequest;
      finishRequest(keepConnectionAlive);
      if (isGuildIcon) {
        emit guildIconDownloadFailed(guildId, errorMessage);
      } else {
        emit avatarDownloadFailed(avatarUserId, errorMessage);
      }
      processNextRequest();
      break;
    }

    if (m_requestType == ChannelMessagesRequest) {
      qDebug() << "[discord-rest] channel messages status" << status;
      if (status == 200) {
        QString parseError;
        QVariantList messages =
            DiscordJsonParser::parseArray(body, &parseError);
        if (!parseError.isEmpty()) {
          failChatRequest(
              QString("Discord REST JSON error: %1").arg(parseError));
          break;
        }

        QString channelId = m_channelId;
        QString beforeMessageId = m_beforeMessageId;
        finishRequest(keepConnectionAlive);
        emit channelMessagesLoaded(channelId, beforeMessageId, messages);
        processNextRequest();
        break;
      }

      failChatRequest(dataErrorMessage("messages", status));
      break;
    }

    if (m_requestType == ChannelHistoryRequest) {
      if (status == 200) {
        QString parseError;
        QVariantList messages =
            DiscordJsonParser::parseArray(body, &parseError);
        if (!parseError.isEmpty()) {
          failChatRequest(
              QString("Discord REST JSON error: %1").arg(parseError));
          break;
        }
        QString channelId = m_channelId;
        QString cursor = m_beforeMessageId;
        finishRequest(keepConnectionAlive);
        emit channelHistoryLoaded(channelId, cursor, messages);
        processNextRequest();
        break;
      }
      failChatRequest(dataErrorMessage("history", status));
      break;
    }

    if (m_requestType == ChannelSearchRequest) {
      qDebug() << "[discord-rest] message search status" << status;
      if ((status == 202 || status == 429) && m_rateLimitRetriesLeft > 0) {
        // 202 = Discord is still indexing the channel.
        QString indexParseError;
        QVariantMap indexBody =
            DiscordJsonParser::parseObject(body, &indexParseError);
        double retryAfterSec =
            indexParseError.isEmpty()
                ? indexBody.value("retry_after").toDouble()
                : 0.0;
        int waitMs = retryAfterSec > 0.0
                         ? static_cast<int>(retryAfterSec * 1000.0) + 100
                         : 2000;
        if (waitMs <= 8000) {
          --m_rateLimitRetriesLeft;
          requeueCurrentRequestForRetry();
          finishRequest(keepConnectionAlive);
          QTimer::singleShot(waitMs, this, SLOT(resumeQueue()));
          break;
        }
      }
      if (status == 200) {
        QString parseError;
        QVariantMap responseObject =
            DiscordJsonParser::parseObject(body, &parseError);
        if (!parseError.isEmpty()) {
          failChatRequest(
              QString("Discord REST JSON error: %1").arg(parseError));
          break;
        }

        // "messages" is a list of groups; take the matching message of each.
        QVariantList hits;
        QVariantList groups = responseObject.value("messages").toList();
        for (int i = 0; i < groups.size(); ++i) {
          if (groups.at(i).type() != QVariant::List) {
            hits.append(groups.at(i));
            continue;
          }
          QVariantList group = groups.at(i).toList();
          for (int j = 0; j < group.size(); ++j) {
            if (group.size() == 1 || group.at(j).toMap().value("hit").toBool()) {
              hits.append(group.at(j));
              break;
            }
          }
        }
        int totalResults = responseObject.value("total_results").toInt();
        QString channelId = m_channelId;
        QString query = m_beforeMessageId;
        int offset = m_threadOffset;
        finishRequest(keepConnectionAlive);
        emit channelSearchLoaded(channelId, query, offset, hits, totalResults);
        processNextRequest();
        break;
      }

      failChatRequest(status == 202
                          ? QString("Discord is still indexing this channel. "
                                    "Try again in a moment.")
                          : QString("Search failed (HTTP %1)").arg(status));
      break;
    }

    if (m_requestType == ChannelPinsRequest) {
      qDebug() << "[discord-rest] channel pins status" << status;
      if (status == 200) {
        QString parseError;
        QVariantMap responseObject =
            DiscordJsonParser::parseObject(body, &parseError);
        if (!parseError.isEmpty()) {
          failChatRequest(
              QString("Discord REST JSON error: %1").arg(parseError));
          break;
        }

        QVariantList items = responseObject.value("items").toList();
        bool hasMore = responseObject.value("has_more").toBool();
        QString channelId = m_channelId;
        QString beforePinnedAt = m_beforeMessageId;
        finishRequest(keepConnectionAlive);
        emit channelPinsLoaded(channelId, beforePinnedAt, items, hasMore);
        processNextRequest();
        break;
      }

      // 403 here means "may not read this channel", not a bad token.
      failChatRequest(status == 403
                          ? QString("No permission to view pinned messages")
                          : dataErrorMessage("pins", status));
      break;
    }

    if (m_requestType == SendMessageRequest ||
        m_requestType == UploadMessageRequest ||
        m_requestType == EditMessageRequest) {
      bool sending = m_requestType == SendMessageRequest ||
                     m_requestType == UploadMessageRequest;
      qDebug() << "[discord-rest]" << (sending ? "send" : "edit") << "status"
               << status;
      if ((sending && status == 200) || (!sending && status == 200)) {
        QString parseError;
        QVariantMap message = DiscordJsonParser::parseObject(body, &parseError);
        if (!parseError.isEmpty()) {
          failChatRequest(
              QString("Discord REST JSON error: %1").arg(parseError));
          break;
        }

        QString channelId = m_channelId;
        QString nonce = m_nonce;
        RequestType finishedType = m_requestType;
        finishRequest(keepConnectionAlive);
        if (finishedType == SendMessageRequest ||
            finishedType == UploadMessageRequest) {
          emit channelMessageSent(channelId, nonce, message);
        } else {
          emit channelMessageEdited(channelId, message);
        }
        processNextRequest();
        break;
      }

      if (sending && status == 429 && m_rateLimitRetriesLeft > 0) {
        // Rejected, not posted: safe to re-send once Discord's requested wait is over.
        double retryAfterSec = 0.0;
        QString rateParseError;
        QVariantMap rateBody =
            DiscordJsonParser::parseObject(body, &rateParseError);
        if (rateParseError.isEmpty()) {
          retryAfterSec = rateBody.value("retry_after").toDouble();
        }
        if (retryAfterSec <= 0.0) {
          struct mg_str *retryHeader = mg_http_get_header(message, "Retry-After");
          if (retryHeader != NULL) {
            retryAfterSec =
                QString::fromUtf8(retryHeader->buf,
                                  static_cast<int>(retryHeader->len))
                    .toDouble();
          }
        }
        int waitMs = static_cast<int>(retryAfterSec * 1000.0) + 250;
        if (retryAfterSec > 0.0 && waitMs <= kMaxAutoRetryAfterMs) {
          --m_rateLimitRetriesLeft;
          qDebug() << "[discord-rest] send rate limited, retrying in" << waitMs
                   << "ms";
          m_nextSendAllowedMs = QDateTime::currentMSecsSinceEpoch() + waitMs;
          requeueCurrentRequestForRetry();
          finishRequest(keepConnectionAlive);
          processNextRequest();
          break;
        }
      }

      failChatRequest(
          dataErrorMessage(sending ? "send message" : "edit message", status));
      break;
    }

    if (m_requestType == DeleteMessageRequest) {
      qDebug() << "[discord-rest] delete status" << status;
      if (status == 204 || status == 200) {
        QString channelId = m_channelId;
        QString messageId = m_messageId;
        finishRequest(keepConnectionAlive);
        emit channelMessageDeleted(channelId, messageId);
        processNextRequest();
        break;
      }

      failChatRequest(dataErrorMessage("delete message", status));
      break;
    }

    if (m_requestType == GuildsRequest || m_requestType == DmChannelsRequest ||
        m_requestType == GuildChannelsRequest) {
      QString requestName =
          m_requestType == GuildsRequest
              ? "guilds"
              : (m_requestType == DmChannelsRequest ? "DM channels"
                                                    : "guild channels");
      qDebug() << "[discord-rest]" << requestName << "status" << status;
      if (status == 200) {
        QString parseError;
        QVariantList items = DiscordJsonParser::parseArray(body, &parseError);
        if (!parseError.isEmpty()) {
          failDataRequest(
              QString("Discord REST JSON error: %1").arg(parseError));
          break;
        }

        QString guildId = m_guildId;
        RequestType finishedType = m_requestType;
        finishRequest(keepConnectionAlive);
        if (finishedType == GuildsRequest) {
          emit guildsLoaded(items);
        } else if (finishedType == DmChannelsRequest) {
          emit dmChannelsLoaded(items);
        } else {
          emit guildChannelsLoaded(guildId, items);
        }
        processNextRequest();
        break;
      }

      failDataRequest(dataErrorMessage(requestName, status));
      break;
    }

    if (m_requestType == SelfGuildMemberRequest) {
      qDebug() << "[discord-rest] self guild member status" << status;
      if (status == 200) {
        QString parseError;
        QVariantMap member = DiscordJsonParser::parseObject(body, &parseError);
        if (!parseError.isEmpty()) {
          failDataRequest(
              QString("Discord REST JSON error: %1").arg(parseError));
          break;
        }

        QString guildId = m_guildId;
        finishRequest(keepConnectionAlive);
        QVariantList roleVariants = member.value("roles").toList();
        QStringList roleIds;
        for (int i = 0; i < roleVariants.size(); ++i) {
          QString roleId = roleVariants.at(i).toString().trimmed();
          if (!roleId.isEmpty()) {
            roleIds.append(roleId);
          }
        }
        emit selfGuildMemberLoaded(guildId, roleIds);
        processNextRequest();
        break;
      }

      failDataRequest(dataErrorMessage("self guild member", status));
      // Log the raw body (as "password login failure body" does): dataErrorMessage()
      // only gives a generic 400, which cannot tell a rejected route from a malformed request.
      qDebug() << "[discord-rest] self guild member failure body" << body;
      break;
    }

    if (m_requestType == ChannelInfoRequest) {
      qDebug() << "[discord-rest] channel info status" << status;
      if (status == 200) {
        QString parseError;
        QVariantMap channel = DiscordJsonParser::parseObject(body, &parseError);
        if (!parseError.isEmpty()) {
          QString channelId = m_channelId;
          finishRequest(keepConnectionAlive);
          emit channelInfoLoadFailed(
              channelId,
              QString("Discord REST JSON error: %1").arg(parseError));
          processNextRequest();
          break;
        }

        QString channelId = m_channelId;
        finishRequest(keepConnectionAlive);
        // DMs have no "guild_id" (toString() on a missing key gives an empty QString),
        // which is the "this is a DM" convention callers expect.
        emit channelInfoLoaded(channelId,
                               channel.value("guild_id").toString(),
                               channel.value("name").toString());
        processNextRequest();
        break;
      }

      QString channelId = m_channelId;
      finishRequest(keepConnectionAlive);
      emit channelInfoLoadFailed(channelId,
                                 dataErrorMessage("channel info", status));
      processNextRequest();
      break;
    }

    if (m_requestType == ActiveThreadsRequest) {
      qDebug() << "[discord-rest] active threads status" << status;
      if (status == 200) {
        // threads/active returns an object {threads, members, has_more}, unlike
        // /guilds/{id}/channels (array), so use parseObject() and read "threads".
        QString parseError;
        QVariantMap responseObject =
            DiscordJsonParser::parseObject(body, &parseError);
        if (!parseError.isEmpty()) {
          failDataRequest(
              QString("Discord REST JSON error: %1").arg(parseError));
          break;
        }

        QVariantList threads = responseObject.value("threads").toList();
        QString channelId = m_channelId;
        finishRequest(keepConnectionAlive);
        emit activeThreadsLoaded(channelId, threads);
        processNextRequest();
        break;
      }

      failDataRequest(dataErrorMessage("active threads", status));
      break;
    }

    if (m_requestType == ArchivedThreadsRequest) {
      qDebug() << "[discord-rest] archived threads status" << status;
      if (status == 200) {
        // Same {threads, members, has_more} shape; has_more tells the UI whether an older page exists.
        QString parseError;
        QVariantMap responseObject =
            DiscordJsonParser::parseObject(body, &parseError);
        if (!parseError.isEmpty()) {
          failDataRequest(
              QString("Discord REST JSON error: %1").arg(parseError));
          break;
        }

        QVariantList threads = responseObject.value("threads").toList();
        bool hasMore = responseObject.value("has_more").toBool();
        QString channelId = m_channelId;
        finishRequest(keepConnectionAlive);
        emit archivedThreadsLoaded(channelId, threads, hasMore);
        processNextRequest();
        break;
      }

      failDataRequest(dataErrorMessage("archived threads", status));
      break;
    }

    if (m_requestType == ThreadSearchRequest) {
      qDebug() << "[discord-rest] thread search status" << status << "offset"
               << m_threadOffset << "sort" << m_threadSortBy;
      if ((status == 202 || status == 429) && m_rateLimitRetriesLeft > 0) {
        // 202 = Discord is still building this channel's search index. Retry shortly
        // (honouring "retry_after" when present, capped) instead of showing an empty list.
        double retryAfterSec = 0.0;
        QString indexParseError;
        QVariantMap indexBody =
            DiscordJsonParser::parseObject(body, &indexParseError);
        if (indexParseError.isEmpty()) {
          retryAfterSec = indexBody.value("retry_after").toDouble();
        }
        int waitMs = retryAfterSec > 0.0
                         ? static_cast<int>(retryAfterSec * 1000.0) + 100
                         : 1000;
        // Below ThreadList.qml's 12s watchdog; a 429 must not be retried too early.
        if (waitMs > 8000) {
          if (status == 429) {
            failDataRequest(dataErrorMessage("thread search", status));
            break;
          }
          waitMs = 8000;
        }
        --m_rateLimitRetriesLeft;
        qDebug() << "[discord-rest] thread search not ready / rate limited, retrying in"
                 << waitMs << "ms";
        requeueCurrentRequestForRetry();
        finishRequest(keepConnectionAlive);
        QTimer::singleShot(waitMs, this, SLOT(resumeQueue()));
        break;
      }

      if (status == 200) {
        QString parseError;
        QVariantMap responseObject =
            DiscordJsonParser::parseObject(body, &parseError);
        if (!parseError.isEmpty()) {
          failDataRequest(
              QString("Discord REST JSON error: %1").arg(parseError));
          break;
        }

        QVariantList threads = responseObject.value("threads").toList();
        bool hasMore = responseObject.value("has_more").toBool();
        int totalResults = responseObject.value("total_results").toInt();
        QString channelId = m_channelId;
        int offset = m_threadOffset;
        QString sortBy = m_threadSortBy;
        finishRequest(keepConnectionAlive);
        emit threadSearchLoaded(channelId, threads, hasMore, offset, sortBy,
                                totalResults);
        processNextRequest();
        break;
      }

      failDataRequest(dataErrorMessage("thread search", status));
      break;
    }

    if (m_requestType == PasswordLoginRequest && m_awaitingFingerprint) {
      qDebug() << "[discord-rest] fingerprint status" << status;
      m_awaitingFingerprint = false;

      if (status == 200) {
        QString parseError;
        QVariantMap response = DiscordJsonParser::parseObject(body, &parseError);
        if (parseError.isEmpty()) {
          QString fingerprint = response.value("fingerprint").toString();
          if (!fingerprint.isEmpty()) {
            m_fingerprint = fingerprint;
          }
        }
      }

      // Proceed to the login either way; the fingerprint only makes a CAPTCHA less likely.
      m_requestSent = false;
      sendPasswordLoginRequest(connection);
      break;
    }

    if (m_requestType == PasswordLoginRequest) {
      qDebug() << "[discord-rest] password login status" << status;
      QString parseError;
      QVariantMap response = DiscordJsonParser::parseObject(body, &parseError);

      if (status == 200 && parseError.isEmpty()) {
        QString token = response.value("token").toString();
        if (!token.isEmpty()) {
          // We already have a token; reuse the existing token-login flow to
          // fetch the current user on this same (keep-alive) connection.
          m_token = token;
          m_requestType = LoginRequest;
          m_requestSent = false;
          sendGetMeRequest(connection);
          break;
        }

        if (response.value("mfa").toBool()) {
          QString ticket = response.value("ticket").toString();
          QString loginInstanceId =
              response.value("login_instance_id").toString();
          if (!ticket.isEmpty()) {
            finishRequest(keepConnectionAlive);
            emit mfaRequired(ticket, loginInstanceId);
            processNextRequest();
            break;
          }
        }

        failWithMessage("Unexpected Discord login response");
        break;
      }

      if (tryHandleCaptcha(keepConnectionAlive, response)) {
        break;
      }

      // Log the raw body on failure: Discord's 50035 errors carry per-field details
      // that authErrorMessage() does not surface.
      qDebug() << "[discord-rest] password login failure body" << body;

      failWithMessage(authErrorMessage(
          status, response, "Invalid email/phone number or password"));
      break;
    }

    if (m_requestType == MfaTotpRequest) {
      qDebug() << "[discord-rest] mfa totp status" << status;
      QString parseError;
      QVariantMap response = DiscordJsonParser::parseObject(body, &parseError);

      if (status == 200 && parseError.isEmpty()) {
        QString token = response.value("token").toString();
        if (!token.isEmpty()) {
          m_token = token;
          m_requestType = LoginRequest;
          m_requestSent = false;
          sendGetMeRequest(connection);
          break;
        }

        failWithMessage("Unexpected Discord verification response");
        break;
      }

      // Log the raw body on failure: Discord's numeric "code" (50035 invalid form body,
      // 60005 invalid TOTP, 60003 MFA required) tells a wrong code from a malformed request.
      qDebug() << "[discord-rest] mfa totp failure body" << body;

      if (tryHandleCaptcha(keepConnectionAlive, response)) {
        break;
      }

      failWithMessage(
          authErrorMessage(status, response, "Invalid verification code"));
      break;
    }

    qDebug() << "[discord-rest] /users/@me status" << status;

    if (status == 200) {
      QString parseError;
      QVariantMap user = DiscordJsonParser::parseObject(body, &parseError);
      if (!parseError.isEmpty()) {
        failWithMessage(QString("Discord REST JSON error: %1").arg(parseError));
        break;
      }

      succeedWithUser(user);
      break;
    }

    failWithMessage(restErrorMessage(status));
    break;
  }

  case MG_EV_ERROR: {
    QString message = QString::fromUtf8(
        eventData ? static_cast<char *>(eventData) : "Discord REST error");
    failWithMessage(message);
    break;
  }

  case MG_EV_CLOSE:
    if (m_connection == connection) {
      m_connection = NULL;
      if (!m_finished) {
        failWithMessage("Discord REST connection closed");
      } else {
        stopTimerIfIdle();
      }
    }
    break;
  }
}

void DiscordRestClient::startTimerIfNeeded() {
  if (m_timerId == 0) {
    m_timerId = startTimer(kPollIntervalMs);
  }
}

void DiscordRestClient::stopTimerIfIdle() {
  if (m_timerId != 0 && m_connection == NULL) {
    killTimer(m_timerId);
    m_timerId = 0;
  }
}

bool DiscordRestClient::tryHandleCaptcha(bool keepConnectionAlive,
                                         const QVariantMap &parsedBody) {
  if (!parsedBody.contains("captcha_key") &&
      !parsedBody.contains("captcha_sitekey")) {
    return false;
  }

  QString sitekey = parsedBody.value("captcha_sitekey").toString();
  QString rqdata = parsedBody.value("captcha_rqdata").toString();
  QString rqtoken = parsedBody.value("captcha_rqtoken").toString();
  if (sitekey.isEmpty()) {
    // No sitekey means a WebView challenge cannot solve it (e.g. captcha_key alone as a
    // plain rejection); let the caller use normal error handling.
    return false;
  }

  QString requestKind;
  if (m_requestType == PasswordLoginRequest) {
    requestKind = "password";
  } else if (m_requestType == MfaTotpRequest) {
    requestKind = "mfa";
  } else {
    return false;
  }

  // Snapshot the in-flight request (live m_login*/m_mfa* fields, cleared later by
  // finishRequest()) so submitCaptchaKey() can replay it after the challenge.
  RestRequest pending;
  pending.type = m_requestType;
  pending.loginEmail = m_loginEmail;
  pending.loginPassword = m_loginPassword;
  pending.mfaTicket = m_mfaTicket;
  pending.mfaLoginInstanceId = m_mfaLoginInstanceId;
  pending.mfaCode = m_mfaCode;
  m_pendingCaptchaRequest = pending;
  m_hasPendingCaptchaRequest = true;

  finishRequest(keepConnectionAlive);
  emit captchaRequired(requestKind, sitekey, rqdata, rqtoken);
  processNextRequest();
  return true;
}

// Rebuilds a RestRequest from the in-flight m_request*/m_login*/m_mfa* fields and
// pushes it to the front of m_requestQueue. Call before finishRequest(), which
// clears those fields (see checkTimeout()/timerEvent()).
void DiscordRestClient::requeueCurrentRequestForRetry() {
  RestRequest retryRequest;
  retryRequest.type = m_requestType;
  retryRequest.requestPath = m_requestPath;
  retryRequest.requestMethod = m_requestMethod;
  retryRequest.requestBody = m_requestBody;
  retryRequest.contentType = m_contentType;
  retryRequest.token = m_token;
  retryRequest.guildId = m_guildId;
  retryRequest.channelId = m_channelId;
  retryRequest.messageId = m_messageId;
  retryRequest.beforeMessageId = m_beforeMessageId;
  retryRequest.threadOffset = m_threadOffset;
  retryRequest.threadSortBy = m_threadSortBy;
  retryRequest.nonce = m_nonce;
  retryRequest.avatarUserId = m_avatarUserId;
  retryRequest.avatarHash = m_avatarHash;
  retryRequest.iconGuildId = m_iconGuildId;
  retryRequest.iconHash = m_iconHash;
  retryRequest.outputPath = m_outputPath;
  retryRequest.loginEmail = m_loginEmail;
  retryRequest.loginPassword = m_loginPassword;
  retryRequest.mfaTicket = m_mfaTicket;
  retryRequest.mfaLoginInstanceId = m_mfaLoginInstanceId;
  retryRequest.mfaCode = m_mfaCode;
  retryRequest.captchaKey = m_captchaKey;
  m_requestQueue.prepend(retryRequest);
}

void DiscordRestClient::finishRequest(bool keepConnectionAlive) {
  if (m_connection != NULL) {
    if (keepConnectionAlive && !m_connection->is_closing) {
      m_idleTicks = 0;
    } else {
      m_connection->fn_data = NULL;
      if (!m_connection->is_closing) {
        m_connection->is_closing = 1;
      }
      m_connection = NULL;
    }
  }
  m_requestType = NoRequest;
  m_requestSent = false;
  m_finished = true;
  m_isProcessing = false;
  m_pollTicks = 0;
  m_requestPath.clear();
  m_requestMethod.clear();
  m_requestBody.clear();
  m_contentType.clear();
  m_guildId.clear();
  m_channelId.clear();
  m_messageId.clear();
  m_beforeMessageId.clear();
  m_threadOffset = 0;
  m_threadSortBy.clear();
  m_nonce.clear();
  m_avatarUserId.clear();
  m_avatarHash.clear();
  m_iconGuildId.clear();
  m_iconHash.clear();
  m_outputPath.clear();
  m_loginEmail.clear();
  // Secure-wipe: the password may live until here (see sendPasswordLoginRequest()), so clear its memory.
  m_loginPassword.fill(QLatin1Char('0'));
  m_loginPassword.clear();
  m_mfaTicket.clear();
  m_mfaLoginInstanceId.clear();
  m_mfaCode.clear();
  m_captchaKey.clear();
  if (keepConnectionAlive && m_connection != NULL) {
    startTimerIfNeeded();
  }
  stopTimerIfIdle();
}

void DiscordRestClient::failWithMessage(const QString &message) {
  if (m_finished) {
    return;
  }
  if (m_requestType == TypingRequest || m_requestType == AckRequest) {
    finishRequest();
    processNextRequest();
    return;
  }

  // A dropped connection while loading pins belongs to the pins panel, not to login.
  if (m_requestType == ChannelPinsRequest ||
      m_requestType == ChannelHistoryRequest) {
    failChatRequest(message);
    return;
  }

  QString safeMessage = message.trimmed();
  if (safeMessage.isEmpty()) {
    safeMessage = "Discord REST error";
  }

  finishRequest();
  emit loginFailed(safeMessage);
  processNextRequest();
}

void DiscordRestClient::failDataRequest(const QString &message) {
  if (m_finished) {
    return;
  }
  if (m_requestType == TypingRequest || m_requestType == AckRequest) {
    finishRequest();
    processNextRequest();
    return;
  }

  QString safeMessage = message.trimmed();
  if (safeMessage.isEmpty()) {
    safeMessage = "Discord REST error";
  }

  finishRequest();
  emit requestFailed(safeMessage);
  processNextRequest();
}

void DiscordRestClient::failChatRequest(const QString &message) {
  if (m_finished) {
    return;
  }
  if (m_requestType == TypingRequest || m_requestType == AckRequest) {
    finishRequest();
    processNextRequest();
    return;
  }

  QString safeMessage = message.trimmed();
  if (safeMessage.isEmpty()) {
    safeMessage = "Discord REST error";
  }

  QString operation;
  if (m_requestType == ChannelMessagesRequest) {
    operation = "messages";
  } else if (m_requestType == ChannelPinsRequest) {
    operation = "pins";
  } else if (m_requestType == ChannelSearchRequest) {
    operation = "search";
  } else if (m_requestType == ChannelHistoryRequest) {
    operation = "history";
  } else if (m_requestType == SendMessageRequest ||
             m_requestType == UploadMessageRequest) {
    operation = "send";
  } else if (m_requestType == EditMessageRequest) {
    operation = "edit";
  } else if (m_requestType == DeleteMessageRequest) {
    operation = "delete";
  }

  QString channelId = m_channelId;
  QString nonce = m_nonce;
  finishRequest();
  emit chatRequestFailed(operation, channelId, nonce, safeMessage);
  processNextRequest();
}
