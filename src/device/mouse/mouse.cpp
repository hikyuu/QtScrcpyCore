#include "mouse.h"
#include "adbprocess.h"
#include "mouseprotocol.h"
#include <QApplication>
#include <QTcpSocket>

/* ------------------------------ MouseWorker ------------------------------ */
// 所有 socket 操作都在 worker 线程执行，UI 线程只负责更新“最新位置邮箱”

namespace {
// 空闲保活心跳间隔：小于常见 Wi-Fi DTIM/省电窗口，避免停顿后首包被缓冲/延迟唤醒
const int kHeartbeatIntervalMs = 100;
} // namespace

MouseWorker::MouseWorker(std::shared_ptr<MouseMailbox> mailbox, QObject *parent)
    : QObject(parent), m_mailbox(std::move(mailbox))
{
}

MouseWorker::~MouseWorker()
{
    closeSocket();
}

void MouseWorker::connectToServer()
{
    if (m_socket) {
        return;
    }

    m_socket = new QTcpSocket(this);
    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, true); // 禁用Nagle

    connect(m_socket, &QTcpSocket::stateChanged, this, [](QAbstractSocket::SocketState state) { qInfo() << "mouse m_socket state changed:" << state; });
    connect(m_socket, &QTcpSocket::readyRead, this, &MouseWorker::onReadyRead);

    m_socket->connectToHost(QHostAddress::LocalHost, 9999);
    // 在 worker 线程里等待，不会卡住 UI
    if (m_socket->waitForConnected()) {
        qDebug() << "forward success";
        m_readBuffer.clear();
        m_lastForegroundPackage.clear();
        // 请求 Android 端在包名变化时回传前台应用，旧版 APK 会把该帧当作心跳忽略
        writePacket(0.0, 0.0, mouseprotocol::kCursorFlagKeepAlive | mouseprotocol::kCursorFlagSubscribeForeground);
        if (!m_heartbeatTimer) {
            m_heartbeatTimer = new QTimer(this);
            m_heartbeatTimer->setInterval(kHeartbeatIntervalMs);
            connect(m_heartbeatTimer, &QTimer::timeout, this, &MouseWorker::sendHeartbeat);
        }
        m_heartbeatTimer->start();
    }
}

void MouseWorker::onReadyRead()
{
    if (!m_socket) {
        return;
    }
    const QVector<QString> changed = mouseprotocol::extractForegroundPackages(m_readBuffer, m_lastForegroundPackage, m_socket->readAll());
    for (const QString &pkg : changed) {
        emit foregroundPackageChanged(pkg);
    }
}

void MouseWorker::flushLatest()
{
    for (;;) {
        double x = 0.5;
        double y = 0.5;
        bool hideCursor = false;
        bool lolCursor = false;
        bool attackCursor = false;
        {
            QMutexLocker locker(&m_mailbox->mutex);
            if (!m_mailbox->hasPending) {
                m_mailbox->flushScheduled = false;
                return;
            }
            x = m_mailbox->x;
            y = m_mailbox->y;
            hideCursor = m_mailbox->hideCursor;
            lolCursor = m_mailbox->lolCursor;
            attackCursor = m_mailbox->attackCursor;
            m_mailbox->hasPending = false;
        }

        sendPos(x, y, hideCursor, lolCursor, attackCursor);

        // 发送期间若又收到新坐标，立即用最新值进入下一轮；不等待定时器、不排队
    }
}

void MouseWorker::sendPos(double x, double y, bool hideCursor, bool lolCursor, bool attackCursor)
{
    writePacket(x, y, mouseprotocol::encodeCursorFlags(hideCursor, lolCursor, attackCursor));
}

void MouseWorker::sendHeartbeat()
{
    writePacket(0.0, 0.0, mouseprotocol::kCursorFlagKeepAlive);
}

void MouseWorker::writePacket(double x, double y, quint32 flags)
{
    if (!m_socket || QAbstractSocket::ConnectedState != m_socket->state()) {
        return;
    }

    const QByteArray data = mouseprotocol::encodeCursorPacket(x, y, flags);
    // 向服务端发送
    m_socket->write(data);
}

void MouseWorker::closeSocket()
{
    if (m_heartbeatTimer) {
        m_heartbeatTimer->stop();
        delete m_heartbeatTimer;
        m_heartbeatTimer = nullptr;
    }
    if (!m_socket) {
        return;
    }

    m_socket->close();
    m_socket->deleteLater();
    m_socket = nullptr;
    m_readBuffer.clear();
    m_lastForegroundPackage.clear();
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

    // socket 统一交给 worker 线程处理
    m_worker = new MouseWorker(m_mailbox);
    m_worker->moveToThread(&m_workerThread);
    connect(&m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &Mouse::requestConnect, m_worker, &MouseWorker::connectToServer);
    connect(this, &Mouse::requestFlush, m_worker, &MouseWorker::flushLatest);
    connect(this, &Mouse::requestClose, m_worker, &MouseWorker::closeSocket);
    connect(m_worker, &MouseWorker::foregroundPackageChanged, this, &Mouse::foregroundPackageChanged);
    m_workerThread.start();

    connect(&m_workProcess, &qsc::AdbProcess::adbProcessResult, this, &Mouse::onAdbProcessResult);
    m_workProcess.forward(m_serial, 9999, "mouse-cursor");
}

Mouse::~Mouse()
{
    stopCapture();
}

void Mouse::stopCapture()
{
    emit requestClose();
    if (m_workerThread.isRunning()) {
        m_workerThread.quit();
        m_workerThread.wait();
    }
    m_workProcess.kill();
}

void Mouse::onAdbProcessResult(qsc::AdbProcess::ADB_EXEC_RESULT processResult)
{
    if (sender() != &m_workProcess) {
        return;
    }
    if (processResult == qsc::AdbProcess::AER_SUCCESS_EXEC) {
        qDebug() << "adb result" << processResult;
        // 由 worker 线程去建连
        emit requestConnect();
        disableTunnelForward();
    }
}

bool Mouse::disableTunnelForward()
{
    qsc::AdbProcess *adb = new qsc::AdbProcess(this);
    if (!adb) {
        return false;
    }
    connect(adb, &qsc::AdbProcess::adbProcessResult, this, [this](const qsc::AdbProcess::ADB_EXEC_RESULT processResult) {
        if (qsc::AdbProcess::AER_SUCCESS_START != processResult) {
            sender()->deleteLater();
        }
    });
    adb->forwardRemove(m_serial, 9999);
    return true;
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
        m_mailbox->hasPending = true;
        if (!m_mailbox->flushScheduled) {
            m_mailbox->flushScheduled = true;
            needFlush = true;
        }
    }
    if (needFlush) {
        emit requestFlush();
    }
}

void Mouse::onMouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize)
{
    // CursorState 负责隐藏时屏蔽与归一化，Mouse 只把有效帧交给 worker
    const CursorFrame frame = m_cursor.onMouseMove(from->localPos(), frameSize, showSize);
    enqueueFrame(frame);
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
