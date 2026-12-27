#ifndef SecurityCodesController_HPP_
#define SecurityCodesController_HPP_

#include <QByteArray>
#include <QObject>
#include <QString>

struct mg_mgr;
struct mg_connection;

// Shows the account's existing 2FA backup codes (Settings > View backup codes).
// Deliberately separate from DiscordRestClient: a failure here must never reach
// the login-failure / logout handling, because the saved session may be the only
// one left. It only reads the token, never retries, always talks to the official
// host, and never logs or stores the password, e-mail key or codes.
class SecurityCodesController : public QObject {
  Q_OBJECT
  Q_PROPERTY(int step READ step NOTIFY changed) // 0 password, 1 e-mail key, 2 codes
  Q_PROPERTY(bool busy READ busy NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(QString codes READ codes NOTIFY changed)

public:
  explicit SecurityCodesController(QObject *parent = 0);
  virtual ~SecurityCodesController();

  int step() const { return m_step; }
  bool busy() const { return m_busy; }
  QString error() const { return m_error; }
  QString codes() const { return m_codes; }

  Q_INVOKABLE void requestEmail(const QString &password);
  Q_INVOKABLE void submitKey(const QString &key);
  Q_INVOKABLE void reset();

Q_SIGNALS:
  void changed();

protected:
  virtual void timerEvent(QTimerEvent *event);

private:
  enum Request { None, Challenge, VerifyPassword, Codes };

  static void eventHandler(struct mg_connection *c, int event, void *data);
  void start(Request request, const QString &path, const QByteArray &body);
  void send(struct mg_connection *c);
  void handleResponse(int status, const QByteArray &body);
  void fail(const QString &message);
  void closeConnection();
  void wipeSecrets();
  void stopTimer();

  mg_mgr *m_mgr;
  mg_connection *m_connection;
  int m_timerId;
  int m_ticks;
  Request m_request;
  QByteArray m_path;
  QByteArray m_body;
  QByteArray m_token;
  QString m_password;
  QByteArray m_mfaJwt;
  QString m_nonce;
  int m_step;
  bool m_busy;
  QString m_error;
  QString m_codes;
};

#endif /* SecurityCodesController_HPP_ */
