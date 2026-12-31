#include "mouse.h"
#include <QDebug>
#include <QMetaObject>

namespace
{
// 隐藏光标模式下活动心跳的限频间隔：只需远小于设备端 5 秒空闲隐藏阈值
const int kActivityIntervalMs = 100;
}

/* --------------------------------- Mouse --------------------------------- */

bool QtWindowCursorHost::hasActiveWindow() const
{
    return QApplication::activeWindow() != nullptr;
}

Mouse::Mouse(QObject *parent, qsc::DeviceParams params) : QObject(parent), m_cursor(&m_cursorHost)
{
    m_serial = params.serial;
    m_mailbox = std::make_shared<MouseMailbox>();
    m_provisioner = new MouseProvisioner(m_serial, this);

    connect(m_provisioner, &MouseProvisioner::probeRequested, this, [this]() {
        emit requestProbe(m_provisioner->localPort());
    });
    connect(m_provisioner, &MouseProvisioner::stateChanged, this, &Mouse::onProvisionStateChanged);
}

Mouse::~Mouse()
{
    stopCapture();
}

void Mouse::start()
{
    if (m_active) {
        return;
    }
    m_active = true;

    m_worker = new MouseWorker(m_mailbox);
    m_worker->moveToThread(&m_workerThread);
    connect(&m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &Mouse::requestProbe, m_worker, &MouseWorker::probe);
    connect(this, &Mouse::requestFlush, m_worker, &MouseWorker::flushLatest);
    connect(this, &Mouse::requestActivity, m_worker, &MouseWorker::sendActivity);
    connect(m_worker, &MouseWorker::probeSucceeded, m_provisioner, &MouseProvisioner::onProbeSucceeded);
    connect(m_worker, &MouseWorker::probeFailed, this, &Mouse::onProbeFailed);
    connect(m_worker, &MouseWorker::connectionLost, m_provisioner, &MouseProvisioner::onConnectionLost);
    connect(m_worker, &MouseWorker::foregroundPackageChanged, this, &Mouse::foregroundPackageChanged);
    m_workerThread.start();

    m_provisioner->start();
}

void Mouse::stopCapture()
{
    const bool hadWork = m_active || m_worker || m_workerThread.isRunning();
    if (!hadWork) {
        return;
    }
    m_active = false;
    m_provisioner->stop();
    if (m_worker && m_workerThread.isRunning()) {
        QMetaObject::invokeMethod(m_worker, "closeSocket", Qt::BlockingQueuedConnection);
    }
    if (m_workerThread.isRunning()) {
        m_workerThread.quit();
        m_workerThread.wait();
    }
    m_worker = nullptr;
    setState(StateStopped, QString());
}

bool Mouse::runLoopbackProbe(int count, int timeoutMs, QVector<qint64> *rttNs, QString *error)
{
    if (error) {
        error->clear();
    }
    if (rttNs) {
        rttNs->clear();
    }
    if (count <= 0) {
        return true;
    }
    if (!m_worker || !m_workerThread.isRunning()) {
        if (error) {
            *error = QStringLiteral("mouse-cursor loopback worker unavailable");
        }
        return false;
    }
    MouseWorker *worker = m_worker;
    QMetaObject::invokeMethod(worker, [worker, count, timeoutMs, rttNs, error]() {
        worker->runLoopbackProbe(count, timeoutMs, rttNs, error);
    }, Qt::BlockingQueuedConnection);
    return !error || error->isEmpty();
}

void Mouse::onProbeFailed(int reason)
{
    if (reason == MouseWorker::ProbePingTimeout) {
        m_provisioner->onProbePingTimeout();
    } else {
        m_provisioner->onProbeConnectFailed();
    }
}

void Mouse::onProvisionStateChanged(MouseProvisioner::State state, const QString &detail)
{
    switch (state) {
    case MouseProvisioner::StateStopped:
        setState(StateStopped, detail);
        break;
    case MouseProvisioner::StateProbing:
        setState(StateProbing, detail);
        break;
    case MouseProvisioner::StatePreparing:
        setState(StatePreparing, detail);
        break;
    case MouseProvisioner::StateConnected:
        setState(StateConnected, detail);
        break;
    case MouseProvisioner::StateError:
        setState(StateError, detail);
        break;
    case MouseProvisioner::StateIncompatible:
        setState(StateIncompatible, detail);
        break;
    }
}

void Mouse::setState(ChannelState state, const QString &detail)
{
    if (m_channelState == state && m_stateDetail == detail) {
        return;
    }
    m_channelState = state;
    m_stateDetail = detail;
    if (state == StateConnected) {
        qInfo().noquote() << QString("mouse-cursor[%1] %2").arg(m_serial, detail);
    } else if (state == StateError || state == StateIncompatible) {
        qWarning().noquote() << QString("mouse-cursor[%1] %2").arg(m_serial, detail);
    } else if (state == StatePreparing) {
        qInfo().noquote() << QString("mouse-cursor[%1] %2").arg(m_serial, detail);
    }
    emit stateChanged(state, detail);
}

void Mouse::enqueueFrame(const CursorFrame &frame)
{
    if (!frame.valid) {
        return;
    }
    bool needFlush = false;
    {
        QMutexLocker locker(&m_mailbox->mutex);
        m_mailbox->x = frame.nx;
        m_mailbox->y = frame.ny;
        m_mailbox->hideCursor = frame.hideCursor;
        m_mailbox->lolCursor = frame.lolCursor;
        m_mailbox->attackCursor = frame.attackCursor;
        m_mailbox->ctrlCursor = frame.ctrlCursor;
        m_mailbox->hasPending = true;
        if (!m_mailbox->flushScheduled) {
            m_mailbox->flushScheduled = true;
            needFlush = true;
        }
    }
    if (needFlush && m_active && m_worker) {
        emit requestFlush();
    }
}

void Mouse::onMouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize)
{
    // CursorState 负责隐藏时屏蔽与归一化，Mouse 只把有效帧交给 worker
    const CursorFrame frame = m_cursor.onMouseMove(from->localPos(), frameSize, showSize);
    if (frame.valid) {
        enqueueFrame(frame);
    } else {
        notifyMouseActivity();
    }
}

void Mouse::notifyMouseActivity()
{
    if (!m_cursor.hideCursor() || !m_active || !m_worker) {
        return;
    }
    if (m_activityThrottle.isValid() && m_activityThrottle.elapsed() < kActivityIntervalMs) {
        return;
    }
    m_activityThrottle.restart();
    emit requestActivity();
}

void Mouse::onHideMouseCursor(const bool hide)
{
    const CursorFrame frame = m_cursor.onHideCursorChanged(hide);
    enqueueFrame(frame);
}

void Mouse::onCursorStyleChanged(const bool lolCursor)
{
    const CursorFrame frame = m_cursor.onCursorStyleChanged(lolCursor);
    enqueueFrame(frame);
}

void Mouse::onAttackCursorChanged(const bool active)
{
    const CursorFrame frame = m_cursor.onAttackCursorChanged(active);
    enqueueFrame(frame);
}

void Mouse::onCtrlCursorChanged(const bool active)
{
    const CursorFrame frame = m_cursor.onCtrlCursorChanged(active);
    enqueueFrame(frame);
}
