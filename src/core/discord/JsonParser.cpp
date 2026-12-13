#include "JsonParser.hpp"

#include "DiscordUtils.hpp"

#include <bb/data/JsonDataAccess>

namespace {

// bb::data::JsonDataAccess flattens nested QVariantLists (channels[id] = [[0, 99]]),
// but Discord closes the connection with code 4002 unless the nested form is sent.
// So "channels" is appended by hand as raw JSON text.
QByteArray injectChannelsField(const QByteArray &payload,
                               const QString &channelId) {
  QByteArray channelIdEscaped =
      channelId.toUtf8().replace("\\", "\\\\").replace("\"", "\\\"");

  QByteArray channelsField = "\"channels\":{\"" + channelIdEscaped +
                             "\":[[0,99]]},";

  // Insert right after the opening brace of "d". Do not search for a literal
  // "\"d\":{": JsonDataAccess spacing varies, and a mismatch silently dropped
  // "channels". Find the quoted "d" key, then walk to its value's first '{'.
  int dKeyPos = payload.indexOf("\"d\"");
  if (dKeyPos < 0) {
    return payload;
  }
  int braceAfterD = payload.indexOf('{', dKeyPos + 3);
  if (braceAfterD < 0) {
    return payload;
  }
  int insertPos = braceAfterD + 1;

  QByteArray result = payload;
  result.insert(insertPos, channelsField);
  return result;
}

} // namespace

DiscordJsonParser::GatewayPayload
DiscordJsonParser::parseGatewayPayload(const QByteArray &bytes) {
  GatewayPayload payload;

  bb::data::JsonDataAccess json;
  QVariant parsed = json.loadFromBuffer(bytes);

  if (json.hasError()) {
    payload.errorMessage = json.error().errorMessage();
    return payload;
  }

  QVariantMap root = parsed.toMap();
  payload.op = valueToInt(root.value("op"), -1);
  payload.sequence = valueToInt(root.value("s"), -1);
  payload.eventName = root.value("t").toString();
  payload.data = root.value("d").toMap();
  payload.valid = true;

  return payload;
}

QVariantMap DiscordJsonParser::parseObject(const QByteArray &bytes,
                                           QString *errorMessage) {
  bb::data::JsonDataAccess json;
  QVariant parsed = json.loadFromBuffer(bytes);

  if (json.hasError()) {
    if (errorMessage != 0) {
      *errorMessage = json.error().errorMessage();
    }
    return QVariantMap();
  }

  if (errorMessage != 0) {
    errorMessage->clear();
  }
  return parsed.toMap();
}

QVariantList DiscordJsonParser::parseArray(const QByteArray &bytes,
                                           QString *errorMessage) {
  bb::data::JsonDataAccess json;
  QVariant parsed = json.loadFromBuffer(bytes);

  if (json.hasError()) {
    if (errorMessage != 0) {
      *errorMessage = json.error().errorMessage();
    }
    return QVariantList();
  }

  if (errorMessage != 0) {
    errorMessage->clear();
  }
  return parsed.toList();
}

QByteArray DiscordJsonParser::buildResumePayload(const QString &token,
                                                 const QString &sessionId,
                                                 int sequence,
                                                 QString *errorMessage) {
  QVariantMap data;
  data["token"] = token;
  data["session_id"] = sessionId;
  data["seq"] = sequence;
  QVariantMap root;
  root["op"] = 6;
  root["d"] = data;

  bb::data::JsonDataAccess json;
  QByteArray payload;
  json.saveToBuffer(root, &payload);
  if (json.hasError()) {
    if (errorMessage != 0) {
      *errorMessage = json.error().errorMessage();
    }
    return QByteArray();
  }
  if (errorMessage != 0) {
    errorMessage->clear();
  }
  return payload;
}

QByteArray DiscordJsonParser::buildIdentifyPayload(const QString &token,
                                                   QString *errorMessage) {
  QVariantMap properties;
  // Must stay identical to DiscordUtils::superPropertiesHeader() (REST): same
  // browser, version, UA and build number on both channels.
  properties["os"] = "Windows";
  properties["browser"] = DiscordUtils::clientBrowserName();
  properties["device"] = "";
  properties["system_locale"] = DiscordUtils::clientLocale();
  properties["browser_user_agent"] =
      QString::fromUtf8(DiscordUtils::desktopUserAgent());
  properties["browser_version"] = DiscordUtils::clientBrowserVersion();
  properties["os_version"] = "10";
  properties["referrer"] = "";
  properties["referring_domain"] = "";
  properties["referrer_current"] = "";
  properties["referring_domain_current"] = "";
  properties["release_channel"] = "stable";
  properties["client_build_number"] = DiscordUtils::clientBuildNumber();
  properties["client_event_source"] = QVariant();

  QVariantMap data;
  data["token"] = token;
  data["capabilities"] = 30717;
  data["properties"] = properties;
  data["large_threshold"] = 250;
  data["guild_subscriptions"] = false;
  QVariantMap presence;
  presence["status"] = "online";
  presence["since"] = QVariant();
  presence["activities"] = QVariantList();
  presence["afk"] = false;
  data["presence"] = presence;

  QVariantMap clientState;
  clientState["guild_versions"] = QVariantMap();
  clientState["highest_last_message_id"] = "0";
  clientState["read_state_version"] = 0;
  clientState["user_guild_settings_version"] = -1;
  clientState["user_settings_version"] = -1;
  clientState["private_channels_version"] = "0";
  clientState["api_code_version"] = 0;
  data["client_state"] = clientState;

  QVariantMap root;
  root["op"] = 2;
  root["d"] = data;

  bb::data::JsonDataAccess json;
  QByteArray payload;
  json.saveToBuffer(root, &payload);

  if (json.hasError()) {
    if (errorMessage != 0) {
      *errorMessage = json.error().errorMessage();
    }
    return QByteArray();
  }

  if (errorMessage != 0) {
    errorMessage->clear();
  }
  return payload;
}

QByteArray DiscordJsonParser::buildGuildSubscribePayload(
    const QString &guildId, const QString &channelId, QString *errorMessage) {
  QVariantMap data;
  QString safeGuildId = guildId.trimmed();
  QString safeChannelId = channelId.trimmed();
  data["guild_id"] = safeGuildId;
  data["typing"] = true;
  data["activities"] = false;
  data["threads"] = true;

  QVariantMap guildSubscriptions;
  guildSubscriptions[safeGuildId] = QVariantList();
  data["guild_subscriptions"] = guildSubscriptions;

  QVariantMap root;
  root["op"] = 14;
  root["d"] = data;

  bb::data::JsonDataAccess json;
  QByteArray payload;
  json.saveToBuffer(root, &payload);

  if (json.hasError()) {
    if (errorMessage != 0) {
      *errorMessage = json.error().errorMessage();
    }
    return QByteArray();
  }

  if (!safeChannelId.isEmpty()) {
    payload = injectChannelsField(payload, safeChannelId);
  }

  if (errorMessage != 0) {
    errorMessage->clear();
  }
  return payload;
}

QByteArray DiscordJsonParser::buildMemberListSyncPayload(
    const QString &guildId, const QString &channelId,
    QString *errorMessage) {
  QVariantMap data;
  QString safeGuildId = guildId.trimmed();
  QString safeChannelId = channelId.trimmed();
  data["guild_id"] = safeGuildId;
  data["typing"] = true;
  data["activities"] = false;
  data["threads"] = true;

  // NO "guild_subscriptions" here — unlike buildGuildSubscribePayload()
  // (used for message lazy-load). See explanation in JsonParser.hpp.

  QVariantMap root2;
  root2["op"] = 14;
  root2["d"] = data;

  bb::data::JsonDataAccess json2;
  QByteArray payload2;
  json2.saveToBuffer(root2, &payload2);

  if (json2.hasError()) {
    if (errorMessage != 0) {
      *errorMessage = json2.error().errorMessage();
    }
    return QByteArray();
  }

  if (!safeChannelId.isEmpty()) {
    payload2 = injectChannelsField(payload2, safeChannelId);
  }

  if (errorMessage != 0) {
    errorMessage->clear();
  }
  return payload2;
}

QByteArray DiscordJsonParser::buildMemberListUnsubscribePayload(
    const QString &guildId, QString *errorMessage) {
  QVariantMap data;
  QString safeGuildId = guildId.trimmed();
  data["guild_id"] = safeGuildId;
  // Deliberately no "channels": this "unsubscribes" the previous range, so the
  // following buildMemberListSyncPayload() counts as a new subscribe and gets a SYNC
  // (see DiscordGateway::sendMemberListSync()).
  data["typing"] = true;
  data["activities"] = false;
  data["threads"] = true;

  QVariantMap root;
  root["op"] = 14;
  root["d"] = data;

  bb::data::JsonDataAccess json;
  QByteArray payload;
  json.saveToBuffer(root, &payload);

  if (json.hasError()) {
    if (errorMessage != 0) {
      *errorMessage = json.error().errorMessage();
    }
    return QByteArray();
  }

  if (errorMessage != 0) {
    errorMessage->clear();
  }
  return payload;
}

QByteArray DiscordJsonParser::buildRequestGuildMembersPayload(
    const QString &guildId, const QStringList &userIds, QString *errorMessage) {
  QVariantMap data;
  data["guild_id"] = guildId.trimmed();
  QVariantList ids;
  for (int i = 0; i < userIds.size() && ids.size() < 100; ++i) {
    QString userId = userIds.at(i).trimmed();
    if (!userId.isEmpty()) {
      ids.append(userId);
    }
  }
  data["user_ids"] = ids;
  data["presences"] = false;

  QVariantMap root;
  root["op"] = 8;
  root["d"] = data;

  bb::data::JsonDataAccess json;
  QByteArray payload;
  json.saveToBuffer(root, &payload);

  if (json.hasError()) {
    if (errorMessage != 0) {
      *errorMessage = json.error().errorMessage();
    }
    return QByteArray();
  }

  if (errorMessage != 0) {
    errorMessage->clear();
  }
  return payload;
}

int DiscordJsonParser::valueToInt(const QVariant &value, int fallback) {
  bool ok = false;
  int result = value.toInt(&ok);
  return ok ? result : fallback;
}

bool DiscordJsonParser::hasJsonToken(const QByteArray &bytes,
                                     const char *compactToken,
                                     const char *spacedToken) {
  return bytes.indexOf(compactToken) >= 0 || bytes.indexOf(spacedToken) >= 0;
}

bool DiscordJsonParser::isLargeReadyPayload(const QByteArray &bytes) {
  return bytes.size() > 262144 &&
         hasJsonToken(bytes, "\"op\":0", "\"op\": 0") &&
         hasJsonToken(bytes, "\"t\":\"READY\"", "\"t\": \"READY\"");
}

QString DiscordJsonParser::extractStringField(const QByteArray &bytes,
                                              const char *fieldName) {
  QByteArray marker = QByteArray("\"") + fieldName + QByteArray("\"");
  int pos = bytes.indexOf(marker);
  if (pos < 0) {
    return QString();
  }

  pos = bytes.indexOf(':', pos + marker.size());
  if (pos < 0) {
    return QString();
  }

  ++pos;
  while (pos < bytes.size() &&
         (bytes.at(pos) == ' ' || bytes.at(pos) == '\t' ||
          bytes.at(pos) == '\r' || bytes.at(pos) == '\n')) {
    ++pos;
  }

  if (pos >= bytes.size() || bytes.at(pos) != '"') {
    return QString();
  }

  ++pos;
  QByteArray value;
  bool escaped = false;
  for (; pos < bytes.size(); ++pos) {
    char ch = bytes.at(pos);
    if (escaped) {
      value.append(ch);
      escaped = false;
    } else if (ch == '\\') {
      escaped = true;
    } else if (ch == '"') {
      break;
    } else {
      value.append(ch);
    }
  }

  return QString::fromUtf8(value.constData(), value.size());
}

bool DiscordJsonParser::extractBoolField(const QByteArray &bytes,
                                         const char *fieldName, bool fallback) {
  QByteArray marker = QByteArray("\"") + fieldName + QByteArray("\"");
  int pos = bytes.indexOf(marker);
  if (pos < 0) {
    return fallback;
  }

  pos = bytes.indexOf(':', pos + marker.size());
  if (pos < 0) {
    return fallback;
  }

  ++pos;
  while (pos < bytes.size() &&
         (bytes.at(pos) == ' ' || bytes.at(pos) == '\t' ||
          bytes.at(pos) == '\r' || bytes.at(pos) == '\n')) {
    ++pos;
  }

  if (bytes.mid(pos, 4) == "true") {
    return true;
  }
  if (bytes.mid(pos, 5) == "false") {
    return false;
  }
  return fallback;
}

QByteArray DiscordJsonParser::extractObjectField(const QByteArray &bytes,
                                                 const char *fieldName) {
  QByteArray marker = QByteArray("\"") + fieldName + QByteArray("\"");
  int pos = bytes.indexOf(marker);
  if (pos < 0) {
    return QByteArray();
  }

  pos = bytes.indexOf(':', pos + marker.size());
  if (pos < 0) {
    return QByteArray();
  }

  ++pos;
  while (pos < bytes.size() &&
         (bytes.at(pos) == ' ' || bytes.at(pos) == '\t' ||
          bytes.at(pos) == '\r' || bytes.at(pos) == '\n')) {
    ++pos;
  }

  if (pos >= bytes.size() || bytes.at(pos) != '{') {
    return QByteArray();
  }

  int start = pos;
  int depth = 0;
  bool inString = false;
  bool escaped = false;
  for (; pos < bytes.size(); ++pos) {
    char ch = bytes.at(pos);
    if (inString) {
      if (escaped) {
        escaped = false;
      } else if (ch == '\\') {
        escaped = true;
      } else if (ch == '"') {
        inString = false;
      }
      continue;
    }

    if (ch == '"') {
      inString = true;
    } else if (ch == '{') {
      ++depth;
    } else if (ch == '}') {
      --depth;
      if (depth == 0) {
        return bytes.mid(start, pos - start + 1);
      }
    }
  }

  return QByteArray();
}

QVariantList DiscordJsonParser::extractArrayField(const QByteArray &bytes,
                                                  const char *fieldName) {
  QByteArray marker = QByteArray("\"") + fieldName + QByteArray("\"");
  int pos = bytes.indexOf(marker);
  if (pos < 0) {
    return QVariantList();
  }

  pos = bytes.indexOf(':', pos + marker.size());
  if (pos < 0) {
    return QVariantList();
  }

  ++pos;
  while (pos < bytes.size() &&
         (bytes.at(pos) == ' ' || bytes.at(pos) == '\t' ||
          bytes.at(pos) == '\r' || bytes.at(pos) == '\n')) {
    ++pos;
  }

  if (pos >= bytes.size() || bytes.at(pos) != '[') {
    return QVariantList();
  }

  int start = pos;
  int depth = 0;
  bool inString = false;
  bool escaped = false;
  for (; pos < bytes.size(); ++pos) {
    char ch = bytes.at(pos);
    if (inString) {
      if (escaped) {
        escaped = false;
      } else if (ch == '\\') {
        escaped = true;
      } else if (ch == '"') {
        inString = false;
      }
      continue;
    }

    if (ch == '"') {
      inString = true;
    } else if (ch == '[') {
      ++depth;
    } else if (ch == ']') {
      --depth;
      if (depth == 0) {
        QByteArray arrayBytes = bytes.mid(start, pos - start + 1);
        return parseArray(arrayBytes);
      }
    }
  }

  return QVariantList();
}
