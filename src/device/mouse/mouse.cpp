#include "mouse.h"
#include "adbprocess.h"
#include <QDataStream>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QTcpSocket>

/* ------------------------------ MouseWorker ------------------------------ */
// 所有 socket 操作都在 worker 线程执行，UI 线程只负责更新“最新位置邮箱”

namespace {
// 二进制帧：小端 float x(4) + float y(4) + uint32 flags(4) = 12 字节
// flags bit0 为 gameMap，bit1 为 KEEPALIVE（心跳，无坐标语义），与 Android 端对应
const int kCursorPacketSize = 12;
const quint32 kCursorFlagGameMap = 0x1;
const quint32 kCursorFlagKeepAlive = 0x2;
// 订阅前台包名：与 KEEPALIVE 同时置位，旧版 APK 会按心跳帧忽略，不会移动指针
const quint32 kCursorFlagSubscribeForeground = 0x4;
// lolm 自定义映射时使用 LOL 端游指针样式（可单独使用，跟随鼠标坐标）
const quint32 kCursorFlagLolCursor = 0x8;
// 普通攻击期间使用红剑指针（仅 LOL_CURSOR 置位时生效）
const quint32 kCursorFlagAttackCursor = 0x10;
// 前台包名回传为 UTF-8 JSON 行，单行缓冲区上限防止异常数据无限增长
const int kMaxForegroundReadBuffer = 64 * 1024;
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
        writePacket(0.0, 0.0, kCursorFlagKeepAlive | kCursorFlagSubscribeForeground);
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
    m_readBuffer.append(m_socket->readAll());
    for (;;) {
        const int newline = m_readBuffer.indexOf('\n');
        if (newline < 0) {
            break;
        }
        const QByteArray line = m_readBuffer.left(newline).trimmed();
        m_readBuffer.remove(0, newline + 1);
        if (line.isEmpty()) {
            continue;
        }
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            continue;
        }
        const QJsonObject obj = doc.object();
        if (obj.value(QStringLiteral("type")).toString() != QStringLiteral("foreground")) {
            continue;
        }
        const QString pkg = obj.value(QStringLiteral("pkg")).toString().trimmed();
        if (pkg.isEmpty() || pkg == m_lastForegroundPackage) {
            continue;
        }
        m_lastForegroundPackage = pkg;
        emit foregroundPackageChanged(pkg);
    }
    if (m_readBuffer.size() > kMaxForegroundReadBuffer) {
        m_readBuffer.clear();
    }
}

void MouseWorker::flushLatest()
{
    for (;;) {
        double x = 0.5;
        double y = 0.5;
        bool gameMap = false;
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
            gameMap = m_mailbox->gameMap;
            lolCursor = m_mailbox->lolCursor;
            attackCursor = m_mailbox->attackCursor;
            m_mailbox->hasPending = false;
        }

        sendPos(x, y, gameMap, lolCursor, attackCursor);

        // 发送期间若又收到新坐标，立即用最新值进入下一轮；不等待定时器、不排队
    }
}

void MouseWorker::sendPos(double x, double y, bool gameMap, bool lolCursor, bool attackCursor)
{
    quint32 flags = gameMap ? kCursorFlagGameMap : 0u;
    if (lolCursor) {
        flags |= kCursorFlagLolCursor;
        if (attackCursor) {
            flags |= kCursorFlagAttackCursor;
        }
    }
    writePacket(x, y, flags);
}

void MouseWorker::sendHeartbeat()
{
    writePacket(0.0, 0.0, kCursorFlagKeepAlive);
}

void MouseWorker::writePacket(double x, double y, quint32 flags)
{
    if (!m_socket || QAbstractSocket::ConnectedState != m_socket->state()) {
        return;
    }

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
    stream << static_cast<float>(x) << static_cast<float>(y) << flags;
    Q_ASSERT(data.size() == kCursorPacketSize);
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

Mouse::Mouse(QObject *parent, qsc::DeviceParams params) : QObject(parent)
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

void Mouse::enqueuePos(double nx, double ny, bool gameMap, bool lolCursor, bool attackCursor)
{
    bool needFlush = false;
    {
        QMutexLocker locker(&m_mailbox->mutex);
        m_mailbox->x = nx;
        m_mailbox->y = ny;
        m_mailbox->gameMap = gameMap;
        m_mailbox->lolCursor = lolCursor;
        m_mailbox->attackCursor = attackCursor;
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
    if (m_hideMouseCursor) {
        return;
    }

    if (m_showSize != showSize) {
        m_frameSize = frameSize;
        m_showSize = showSize;
    }

    // 归一化到 [0,1]：只关心鼠标在显示区内的相对位置，
    // 与视频帧分辨率彻底解耦(手机端按自己的屏幕尺寸还原)，因此随便改分辨率都不会错位
    const double nx = qBound(0.0, from->localPos().x() / showSize.width(), 1.0);
    const double ny = qBound(0.0, from->localPos().y() / showSize.height(), 1.0);
    m_lastNx = nx;
    m_lastNy = ny;

    // 只更新最新值并唤醒 worker；worker 未处理完前到达的事件会被合并，不会排队落后
    enqueuePos(nx, ny, m_hideMouseCursor, m_lolCursorStyle, m_attackCursorActive);
}

void Mouse::onHideMouseCursor(const bool hide)
{
    m_hideMouseCursor = hide;
    const QWidget *activeWindow = QApplication::activeWindow();
    if (activeWindow) {
        if (!hide && m_lolCursorStyle) {
            // 自定义映射下失去/恢复窗口激活时只恢复 PC 光标，保留 LOL 指针样式与原位置，
            // 避免手机端退回默认黄色箭头
            enqueuePos(m_lastNx, m_lastNy, false, m_lolCursorStyle, m_attackCursorActive);
        } else {
            // 归一化中心点，不再依赖帧尺寸(此前 m_frameSize 未初始化时会发出 0,0)
            enqueuePos(0.5, 0.5, m_hideMouseCursor, m_lolCursorStyle, m_attackCursorActive);
        }
    }
}

void Mouse::onCursorStyleChanged(const bool lolCursor)
{
    if (m_lolCursorStyle == lolCursor) {
        return;
    }
    m_lolCursorStyle = lolCursor;
    if (!m_lolCursorStyle) {
        m_attackCursorActive = false;
    }
    if (!m_hideMouseCursor) {
        // 非隐藏模式（例如 MOBA 自定义映射）下鼠标移动帧会带上最新样式，这里先原地刷新一次
        enqueuePos(m_lastNx, m_lastNy, m_hideMouseCursor, m_lolCursorStyle, m_attackCursorActive);
    }
}

void Mouse::onAttackCursorChanged(const bool active)
{
    m_attackCursorActive = active;
    if (m_hideMouseCursor || m_lolCursorStyle) {
        // 隐藏模式下鼠标坐标事件被屏蔽，非隐藏模式下也可能没有新的鼠标移动，
        // 因此普攻状态变化时都需要主动下发一帧（非隐藏模式沿用最后鼠标位置，避免指针跳到中心）
        const double nx = m_hideMouseCursor ? 0.5 : m_lastNx;
        const double ny = m_hideMouseCursor ? 0.5 : m_lastNy;
        enqueuePos(nx, ny, m_hideMouseCursor, m_lolCursorStyle, m_attackCursorActive);
    }
}
