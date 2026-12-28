#ifndef AboutController_HPP_
#define AboutController_HPP_

#include <QObject>
#include <QString>

namespace bb {
namespace system {
class InvokeManager;
class InvokeTargetReply;
}
}

// Updates are left to an app installed on the device: BlackBerry World first, Bar Installer
// next, then the GitHub releases page in the
// browser. BBCord itself downloads and checks nothing.
class AboutController : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)

public:
  explicit AboutController(QObject *parent = 0);

  QString statusText() const { return m_statusText; }
  Q_INVOKABLE void openUpdater();

Q_SIGNALS:
  void statusChanged();

private Q_SLOTS:
  void onInvokeFinished();

private:
  void tryNextTarget();
  void setStatus(const QString &text);

  bb::system::InvokeManager *m_invoke;
  bb::system::InvokeTargetReply *m_reply;
  int m_targetIndex;
  QString m_statusText;
};

#endif /* AboutController_HPP_ */
