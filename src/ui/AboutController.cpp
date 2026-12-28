#include "AboutController.hpp"

#include <bb/system/InvokeManager>
#include <bb/system/InvokeReplyError>
#include <bb/system/InvokeRequest>
#include <bb/system/InvokeTargetReply>

#include <QDebug>

namespace {
struct UpdaterTarget {
  const char *id;
  const char *mimeType; // 0 = none
  const char *uri;      // 0 = none
};

// Tried in order until one of them opens.
const UpdaterTarget kTargets[] = {
    // Community BlackBerry World: id and type taken from its MANIFEST.MF.
    {"ru.myblackberry.blackberryworld.invoke", "application/vnd.blackberryworld",
     0},
    // Bar Installer: ids NOT confirmed against its manifest yet.
    {"com.tbbx.barinstaller.pps.invoke", 0, 0},
    {"com.tbbx.barinstaller.pps", 0, 0},
    // Neither app: the browser. Not /releases/latest, which skips pre-releases.
    {"sys.browser", "text/html",
     "https://github.com/BBerryLife/bbcord/releases"}};
const int kTargetCount = sizeof(kTargets) / sizeof(kTargets[0]);
} // namespace

AboutController::AboutController(QObject *parent)
    : QObject(parent), m_invoke(new bb::system::InvokeManager(this)),
      m_reply(0), m_targetIndex(0) {}

void AboutController::openUpdater() {
  if (m_reply) {
    return;
  }
  m_targetIndex = 0;
  setStatus(QString());
  tryNextTarget();
}

void AboutController::tryNextTarget() {
  if (m_targetIndex >= kTargetCount) {
    setStatus(tr("Could not open BlackBerry World, Bar Installer or the browser."));
    return;
  }

  const UpdaterTarget &target = kTargets[m_targetIndex];
  bb::system::InvokeRequest request;
  request.setTarget(target.id);
  request.setAction("bb.action.OPEN");
  if (target.mimeType) {
    request.setMimeType(target.mimeType);
  }

  if (target.uri) {
    request.setUri(QString::fromLatin1(target.uri));
  }

  m_reply = m_invoke->invoke(request);
  if (!m_reply) {
    ++m_targetIndex;
    tryNextTarget();
    return;
  }
  m_reply->setParent(this);
  connect(m_reply, SIGNAL(finished()), this, SLOT(onInvokeFinished()));
}

void AboutController::onInvokeFinished() {
  if (!m_reply) {
    return;
  }
  const bool opened =
      m_reply->error() == bb::system::InvokeReplyError::None;
  qDebug() << "[about] invoke" << kTargets[m_targetIndex].id << "opened" << opened
           << "error" << static_cast<int>(m_reply->error());
  m_reply->deleteLater();
  m_reply = 0;
  if (!opened) {
    ++m_targetIndex;
    tryNextTarget();
  }
}

void AboutController::setStatus(const QString &text) {
  m_statusText = text;
  emit statusChanged();
}
