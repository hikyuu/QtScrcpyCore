#include "mouse.h"
#include "adbprocess.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>

/* ------------------------------ MouseWorker ------------------------------ */
// 所有 socket 操作都在 worker 线程执行，UI 线程只负责算坐标 + 投递

MouseWorker::MouseWorker(QObject *parent) : QObject(parent) {}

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
        m_socket->write("Hello, server!\n");
    }
}

void MouseWorker::sendPos(double x, double y, bool gameMap)
{
    if (!m_socket || QAbstractSocket::ConnectedState != m_socket->state()) {
        return;
    }

    const QJsonObject json = {
        { "x", x },
        { "y", y },
        { "gameMap", gameMap },
    };
    QByteArray data = QJsonDocument(json).toJson(QJsonDocument::Compact);
    data.push_back('\n');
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
    // QElapsedTimer 默认构造是 invalid 状态(t1 = 0x8000000000000000)，
    // 不 start() 直接 elapsed() 会因 64 位溢出环绕，返回"系统开机毫秒数"的截断值,
    // 开机时长 mod 2^32 落在 [2^31, 2^32) 时该值为负，导致 time < 7 恒成立、永远不发数据。
    elapsedTimer.start();

    // socket 统一交给 worker 线程处理
    m_worker = new MouseWorker();
    m_worker->moveToThread(&m_workerThread);
    connect(&m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &Mouse::requestConnect, m_worker, &MouseWorker::connectToServer);
    connect(this, &Mouse::requestSendPos, m_worker, &MouseWorker::sendPos);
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
        // 由 worker 线程去建连并发 Hello
        emit requestConnect();
        disableTunnelForward();
    }
}

bool Mouse::disableTunnelForward()
{
    qsc::AdbProcess *adb = new qsc::AdbProcess();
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

void Mouse::onMouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize)
{
    if (m_hideMouseCursor) {
        return;
    }

    const qint64 time = elapsedTimer.elapsed();

    if (time < 7) {
        return;
    }

    elapsedTimer.restart();

    if (m_showSize != showSize) {
        m_frameSize = frameSize;
        m_showSize = showSize;
    }

    // 归一化到 [0,1]：只关心鼠标在显示区内的相对位置，
    // 与视频帧分辨率彻底解耦(手机端按自己的屏幕尺寸还原)，因此随便改分辨率都不会错位
    const double nx = qBound(0.0, from->localPos().x() / showSize.width(), 1.0);
    const double ny = qBound(0.0, from->localPos().y() / showSize.height(), 1.0);

    // 投递给 worker 发送；worker 内部会自行判断 socket 是否已连接
    emit requestSendPos(nx, ny, m_hideMouseCursor);
}

void Mouse::onHideMouseCursor(const bool hide)
{
    m_hideMouseCursor = hide;
    const QWidget *activeWindow = QApplication::activeWindow();
    if (activeWindow) {
        // 归一化中心点，不再依赖帧尺寸(此前 m_frameSize 未初始化时会发出 0,0)
        emit requestSendPos(0.5, 0.5, m_hideMouseCursor);
    }
}
