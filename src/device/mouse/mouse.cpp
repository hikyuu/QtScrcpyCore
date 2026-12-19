#include "mouse.h"
#include "adbprocess.h"
#include <QDataStream>
#include <QIODevice>
#include <QTcpSocket>

/* ------------------------------ MouseWorker ------------------------------ */
// 所有 socket 操作都在 worker 线程执行，UI 线程只负责更新“最新位置邮箱”

namespace {
// 二进制帧：小端 float x(4) + float y(4) + uint32 flags(4) = 12 字节
// flags bit0 为 gameMap，与 Android 端 MouseAccessibilityService 对应
const int kCursorPacketSize = 12;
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

    m_socket->connectToHost(QHostAddress::LocalHost, 9999);
    // 在 worker 线程里等待，不会卡住 UI
    if (m_socket->waitForConnected()) {
        qDebug() << "forward success";
    }
}

void MouseWorker::flushLatest()
{
    for (;;) {
        double x = 0.5;
        double y = 0.5;
        bool gameMap = false;
        {
            QMutexLocker locker(&m_mailbox->mutex);
            if (!m_mailbox->hasPending) {
                m_mailbox->flushScheduled = false;
                return;
            }
            x = m_mailbox->x;
            y = m_mailbox->y;
            gameMap = m_mailbox->gameMap;
            m_mailbox->hasPending = false;
        }

        sendPos(x, y, gameMap);

        // 发送期间若又收到新坐标，立即用最新值进入下一轮；不等待定时器、不排队
    }
}

void MouseWorker::sendPos(double x, double y, bool gameMap)
{
    if (!m_socket || QAbstractSocket::ConnectedState != m_socket->state()) {
        return;
    }

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
    stream << static_cast<float>(x) << static_cast<float>(y)
           << static_cast<quint32>(gameMap ? 1u : 0u);
    Q_ASSERT(data.size() == kCursorPacketSize);
    // 向服务端发送
    m_socket->write(data);
}

void MouseWorker::closeSocket()
{
    if (!m_socket) {
        return;
    }

    m_socket->close();
    m_socket->deleteLater();
    m_socket = nullptr;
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

void Mouse::enqueuePos(double nx, double ny, bool gameMap)
{
    bool needFlush = false;
    {
        QMutexLocker locker(&m_mailbox->mutex);
        m_mailbox->x = nx;
        m_mailbox->y = ny;
        m_mailbox->gameMap = gameMap;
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

    // 只更新最新值并唤醒 worker；worker 未处理完前到达的事件会被合并，不会排队落后
    enqueuePos(nx, ny, m_hideMouseCursor);
}

void Mouse::onHideMouseCursor(const bool hide)
{
    m_hideMouseCursor = hide;
    const QWidget *activeWindow = QApplication::activeWindow();
    if (activeWindow) {
        // 归一化中心点，不再依赖帧尺寸(此前 m_frameSize 未初始化时会发出 0,0)
        enqueuePos(0.5, 0.5, m_hideMouseCursor);
    }
}
