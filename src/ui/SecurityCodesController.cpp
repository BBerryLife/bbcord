#include "SecurityCodesController.hpp"

#include "../core/discord/DiscordUtils.hpp"
#include "../core/discord/JsonParser.hpp"

#include <QSettings>
#include <QStringList>
#include <QTimerEvent>
#include <QVariantList>
#include <QVariantMap>

#include <bb/data/JsonDataAccess>

extern "C" {
#include "mongoose.h"
}
#include "../core/discord/TlsTrust.hpp"

#include <string.h>

namespace {
const char *kHost = "discord.com";
const int kPollMs = 20;
const int kTimeoutTicks = 30000 / kPollMs;

QByteArray toJson(const QVariantMap &data) {
  bb::data::JsonDataAccess json;
  QByteArray body;
  json.saveToBuffer(data, &body);
  return body;
}
} // namespace

SecurityCodesController::SecurityCodesController(QObject *parent)
    : QObject(parent), m_mgr(new mg_mgr), m_connection(0), m_timerId(0),
      m_ticks(0), m_request(None), m_step(0), m_busy(false) {
  mg_mgr_init(m_mgr);
  m_mgr->dnstimeout = 10000;
}

SecurityCodesController::~SecurityCodesController() {
  closeConnection();
  mg_mgr_free(m_mgr);
  delete m_mgr;
}

void SecurityCodesController::requestEmail(const QString &password) {
  if (m_busy) {
    return;
  }
  QSettings settings;
  m_token = settings.value("auth/token").toString().trimmed().toUtf8();
  if (m_token.isEmpty()) {
    fail("No saved session on this device");
    return;
  }
  if (password.isEmpty()) {
    fail("Enter your password");
    return;
  }
  m_password = password;
  m_mfaJwt.clear();
  QVariantMap payload;
  payload["password"] = password;
  start(Challenge, "/api/v9/auth/verify/view-backup-codes-challenge",
        toJson(payload));
}

void SecurityCodesController::submitKey(const QString &key) {
  if (m_busy || m_nonce.isEmpty()) {
    return;
  }
  QString trimmed = key.trimmed();
  if (trimmed.isEmpty()) {
    fail("Enter the key from the e-mail");
    return;
  }
  QVariantMap payload;
  payload["key"] = trimmed;
  payload["nonce"] = m_nonce;
  payload["regenerate"] = false; // never replace the existing codes
  start(Codes, "/api/v9/users/@me/mfa/codes-verification", toJson(payload));
}

void SecurityCodesController::reset() {
  closeConnection();
  stopTimer();
  wipeSecrets();
  m_codes.clear();
  m_error.clear();
  m_step = 0;
  m_busy = false;
  emit changed();
}

void SecurityCodesController::start(Request request, const QString &path,
                                    const QByteArray &body) {
  closeConnection();
  m_request = request;
  m_path = path.toUtf8();
  m_body = body;
  m_ticks = 0;
  m_busy = true;
  m_error.clear();
  emit changed();

  m_connection = mg_http_connect(m_mgr, "https://discord.com",
                                 SecurityCodesController::eventHandler, this);
  if (m_connection == 0) {
    fail("Could not connect to Discord");
    return;
  }
  if (m_timerId == 0) {
    m_timerId = startTimer(kPollMs);
  }
}

void SecurityCodesController::send(struct mg_connection *c) {
  QByteArray userAgent = DiscordUtils::desktopUserAgent();
  QByteArray clientHeaders = DiscordUtils::apiClientHeaders();
  QByteArray mfaHeader =
      m_mfaJwt.isEmpty()
          ? QByteArray()
          : ("X-Discord-MFA-Authorization: " + m_mfaJwt + "\r\n");
  mg_printf(c,
            "POST %s HTTP/1.1\r\n"
            "Host: %s\r\n"
            "Authorization: %s\r\n"
            "User-Agent: %s\r\n"
            "%s"
            "%s"
            "Accept: application/json\r\n"
            "Content-Type: application/json\r\n"
            "Content-Length: %d\r\n"
            "Connection: close\r\n\r\n",
            m_path.constData(), kHost, m_token.constData(),
            userAgent.constData(), clientHeaders.constData(),
            mfaHeader.constData(), static_cast<int>(m_body.size()));
  mg_send(c, m_body.constData(), static_cast<size_t>(m_body.size()));
}

void SecurityCodesController::eventHandler(struct mg_connection *c, int event,
                                           void *data) {
  SecurityCodesController *self =
      static_cast<SecurityCodesController *>(c->fn_data);
  if (self == 0) {
    return;
  }
  if (event == MG_EV_CONNECT) {
    struct mg_tls_opts opts;
    memset(&opts, 0, sizeof(opts));
    opts.name = mg_str(kHost);
    TlsTrust::apply(&opts);
    mg_tls_init(c, &opts);
  } else if (event == MG_EV_TLS_HS) {
    self->send(c);
  } else if (event == MG_EV_HTTP_MSG) {
    struct mg_http_message *message =
        static_cast<struct mg_http_message *>(data);
    int status = mg_http_status(message);
    QByteArray body(message->body.buf, static_cast<int>(message->body.len));
    self->closeConnection();
    self->handleResponse(status, body);
  } else if (event == MG_EV_ERROR) {
    // mongoose closes the connection next; MG_EV_CLOSE drops the pointer.
    self->fail("Network error: " +
               QString::fromUtf8(static_cast<const char *>(data)));
  } else if (event == MG_EV_CLOSE) {
    self->m_connection = 0;
    if (self->m_busy) {
      self->fail("Discord closed the connection");
    }
  }
}

void SecurityCodesController::handleResponse(int status,
                                             const QByteArray &body) {
  QString parseError;
  QVariantMap response = DiscordJsonParser::parseObject(body, &parseError);

  // Discord may ask to re-verify before a sensitive action (error 60003).
  if (status == 401 && response.value("code").toInt() == 60003 &&
      m_request == Challenge && m_mfaJwt.isEmpty()) {
    QVariantMap mfa = response.value("mfa").toMap();
    QStringList methods;
    foreach (const QVariant &method, mfa.value("methods").toList()) {
      methods << method.toMap().value("type").toString();
    }
    if (!methods.contains("password")) {
      fail("Discord asks for another verification method: " +
           methods.join(", "));
      return;
    }
    QVariantMap payload;
    payload["ticket"] = mfa.value("ticket").toString();
    payload["mfa_type"] = QString("password");
    payload["data"] = m_password;
    start(VerifyPassword, "/api/v9/mfa/finish", toJson(payload));
    return;
  }

  if (status != 200 || !parseError.isEmpty()) {
    if (response.contains("captcha_sitekey")) {
      fail("Discord asks for a CAPTCHA (not supported here yet)");
      return;
    }
    // Show the server's answer as is; it holds no codes on failure.
    fail(QString("HTTP %1: %2")
             .arg(status)
             .arg(QString::fromUtf8(body.left(400))));
    return;
  }

  if (m_request == VerifyPassword) {
    m_mfaJwt = response.value("token").toString().toUtf8();
    if (m_mfaJwt.isEmpty()) {
      fail("Unexpected verification response");
      return;
    }
    QVariantMap payload;
    payload["password"] = m_password;
    start(Challenge, "/api/v9/auth/verify/view-backup-codes-challenge",
          toJson(payload));
    return;
  }

  if (m_request == Challenge) {
    m_nonce = response.value("nonce").toString();
    if (m_nonce.isEmpty()) {
      fail("Unexpected response (no nonce)");
      return;
    }
    m_password.fill(QLatin1Char('0'));
    m_password.clear();
    m_body.fill('0');
    m_body.clear();
    m_step = 1;
  } else {
    QStringList lines;
    foreach (const QVariant &item, response.value("backup_codes").toList()) {
      QVariantMap code = item.toMap();
      QString line = code.value("code").toString();
      if (code.value("consumed").toBool()) {
        line += "  (used)";
      }
      lines << line;
    }
    if (lines.isEmpty()) {
      fail("Discord returned no backup codes");
      return;
    }
    m_codes = lines.join("\n");
    m_step = 2;
    wipeSecrets();
  }
  m_request = None;
  m_busy = false;
  emit changed();
}

void SecurityCodesController::fail(const QString &message) {
  m_request = None;
  m_busy = false;
  m_password.fill(QLatin1Char('0'));
  m_password.clear();
  m_body.fill('0');
  m_body.clear();
  m_error = message;
  emit changed();
}

void SecurityCodesController::closeConnection() {
  if (m_connection != 0) {
    m_connection->fn_data = 0;
    m_connection->is_closing = 1;
    m_connection = 0;
  }
}

void SecurityCodesController::wipeSecrets() {
  m_password.fill(QLatin1Char('0'));
  m_password.clear();
  m_body.fill('0');
  m_body.clear();
  m_token.clear();
  m_mfaJwt.clear();
  m_nonce.clear();
}

void SecurityCodesController::stopTimer() {
  if (m_timerId != 0) {
    killTimer(m_timerId);
    m_timerId = 0;
  }
}

void SecurityCodesController::timerEvent(QTimerEvent *event) {
  if (event->timerId() != m_timerId) {
    return;
  }
  mg_mgr_poll(m_mgr, 0);
  if (!m_busy) {
    stopTimer();
  } else if (++m_ticks > kTimeoutTicks) {
    closeConnection();
    fail("Timed out. Check the network and try again");
  }
}
