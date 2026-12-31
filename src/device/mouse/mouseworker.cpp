#include "mouseworker.h"
#include "inputlatency.h"
#include "mouseprotocol.h"
#include <QAbstractSocket>
#include <QEventLoop>
#include <QHostAddress>
#include <QMetaObject>
#include <QTcpSocket>
#include <QTimer>

namespace {

// 空闲保活心跳间隔：小于常见 Wi-Fi DTIM/省电窗口，避免停顿后首包被缓冲/延迟唤醒
const int kHeartbeatIntervalMs = 100;
const int kConnectTimeoutMs = 500;
const int kHandshakeTimeoutMs = 400;

} // namespace

MouseWorker::MouseWorker(std::shared_ptr<MouseMailbox> mailbox, QObject *parent)
    : QObject(parent), m_mailbox(std::move(mailbox))
{
    m_heartbeatTimer = new QTimer(this);
    m_heartbeatTimer->setInterval(kHeartbeatIntervalMs);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &MouseWorker::sendHeartbeat);

    m_handshakeTimer = new QTimer(this);
    m_handshakeTimer->setSingleShot(true);
    connect(m_handshakeTimer, &QTimer::timeout, this, &MouseWorker::onHandshakeTimeout);
}

MouseWorker::~MouseWorker()
{
    closeSocket();
}

void MouseWorker::probe(quint16 port)
{
    closeSocket();

    m_socket = new QTcpSocket(this);
    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, true); // 禁用Nagle
    connect(m_socket, &QAbstractSocket::disconnected, this, &MouseWorker::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &MouseWorker::onReadyRead);

    m_socket->connectToHost(QHostAddress::LocalHost, port);
    // 在 worker 线程里等待，不会卡住 UI
    if (!m_socket->waitForConnected(kConnectTimeoutMs)) {
        closeSocket();
        emit probeFailed(ProbeConnectFailed);
        return;
    }

    m_readBuffer.clear();
    m_lastForegroundPackage.clear();
    m_handshakePending = true;
    m_handshakeSeq = ++m_nextHandshakeSeq;
    if (m_handshakeSeq == 0) {
        m_handshakeSeq = ++m_nextHandshakeSeq;
    }
    m_socket->write(mouseprotocol::encodePingPacket(m_handshakeSeq));
    m_socket->flush();
    m_handshakeTimer->start(kHandshakeTimeoutMs);
}

void MouseWorker::startStreaming()
{
    m_handshakePending = false;
    m_handshakeTimer->stop();
    m_streaming = true;
    // 请求 Android 端在包名变化时回传前台应用，旧版 APK 会把该帧当作心跳忽略
    writePacket(0.0, 0.0, mouseprotocol::kCursorFlagKeepAlive | mouseprotocol::kCursorFlagSubscribeForeground);
    m_heartbeatTimer->start();
    emit probeSucceeded();
}

void MouseWorker::onHandshakeTimeout()
{
    if (!m_handshakePending) {
        return;
    }
    closeSocket();
    emit probeFailed(ProbePingTimeout);
}

void MouseWorker::onDisconnected()
{
    if (m_streaming) {
        closeSocket();
        emit connectionLost();
    } else if (m_handshakePending) {
        closeSocket();
        emit probeFailed(ProbeConnectFailed);
    }
}

void MouseWorker::onReadyRead()
{
    if (!m_socket) {
        return;
    }
    const mouseprotocol::IncomingLineEvents events =
        mouseprotocol::processIncomingLines(m_readBuffer, m_lastForegroundPackage, m_socket->readAll());
    for (const QString &pkg : events.foregroundPackages) {
        emit foregroundPackageChanged(pkg);
    }
    for (const quint32 seq : events.pongSequences) {
        if (m_handshakePending && seq == m_handshakeSeq) {
            startStreaming();
            continue;
        }
        if (m_probeWaiting && seq == m_probeExpectedSeq) {
            m_probeWaiting = false;
            m_probeReplyNs = qsc::monotonicNanos();
            emit loopbackProbeReplied();
        }
    }
}

void MouseWorker::runLoopbackProbe(int count, int timeoutMs, QVector<qint64> *rttNs, QString *error)
{
    if (rttNs) {
        rttNs->clear();
    }
    if (error) {
        error->clear();
    }
    if (count <= 0) {
        return;
    }
    if (!m_socket || !m_streaming || QAbstractSocket::ConnectedState != m_socket->state()) {
        if (error) {
            *error = QStringLiteral("mouse-cursor loopback channel not connected");
        }
        return;
    }
    if (timeoutMs < 50) {
        timeoutMs = 50;
    }
    if (timeoutMs > 10000) {
        timeoutMs = 10000;
    }

    QString failure;
    for (int i = 0; i < count; ++i) {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        const QMetaObject::Connection timeoutConn = QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        const QMetaObject::Connection replyConn =
            QObject::connect(this, &MouseWorker::loopbackProbeReplied, &loop, &QEventLoop::quit);

        quint32 seq = static_cast<quint32>(qsc::monotonicNanos()) + static_cast<quint32>(i) + 1;
        if (seq == 0) {
            seq = 1;
        }
        m_probeWaiting = true;
        m_probeExpectedSeq = seq;
        m_probeReplyNs = -1;
        const qint64 startNs = qsc::monotonicNanos();
        m_socket->write(mouseprotocol::encodePingPacket(seq));
        m_socket->flush();

        timer.start(timeoutMs);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
        const bool replied = m_probeReplyNs >= 0;
        m_probeWaiting = false;
        m_probeExpectedSeq = 0;
        QObject::disconnect(timeoutConn);
        QObject::disconnect(replyConn);

        if (!replied) {
            failure = QString("mouse-cursor loopback no reply within %1 ms (old APK or channel disconnected)").arg(timeoutMs);
            break;
        }
        if (rttNs) {
            rttNs->append(m_probeReplyNs - startNs);
        }
    }
    if (!failure.isEmpty() && error) {
        *error = failure;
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
        bool ctrlCursor = false;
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
            ctrlCursor = m_mailbox->ctrlCursor;
            m_mailbox->hasPending = false;
        }

        sendPos(x, y, hideCursor, lolCursor, attackCursor, ctrlCursor);

        // 发送期间若又收到新坐标，立即用最新值进入下一轮；不等待定时器、不排队
    }
}

void MouseWorker::sendPos(double x, double y, bool hideCursor, bool lolCursor, bool attackCursor, bool ctrlCursor)
{
    writePacket(x, y, mouseprotocol::encodeCursorFlags(hideCursor, lolCursor, attackCursor, ctrlCursor));
}

void MouseWorker::sendHeartbeat()
{
    writePacket(0.0, 0.0, mouseprotocol::kCursorFlagKeepAlive);
}

void MouseWorker::sendActivity()
{
    if (!m_streaming || !m_socket || QAbstractSocket::ConnectedState != m_socket->state()) {
        return;
    }
    m_socket->write(mouseprotocol::encodeActivityPacket());
}

void MouseWorker::writePacket(double x, double y, quint32 flags)
{
    if (!m_streaming || !m_socket || QAbstractSocket::ConnectedState != m_socket->state()) {
        return;
    }

    const QByteArray data = mouseprotocol::encodeCursorPacket(x, y, flags);
    m_socket->write(data);
}

void MouseWorker::closeSocket()
{
    m_handshakePending = false;
    if (m_handshakeTimer) {
        m_handshakeTimer->stop();
    }
    if (m_heartbeatTimer) {
        m_heartbeatTimer->stop();
    }
    m_streaming = false;
    if (m_socket) {
        QTcpSocket *socket = m_socket;
        m_socket = nullptr;
        QObject::disconnect(socket, nullptr, this, nullptr);
        socket->abort();
        socket->deleteLater();
    }
    m_readBuffer.clear();
    m_lastForegroundPackage.clear();
    m_probeWaiting = false;
    m_probeExpectedSeq = 0;
    m_probeReplyNs = -1;
}
