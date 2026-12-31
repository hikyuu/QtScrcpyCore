#ifndef MOUSEWORKER_H
#define MOUSEWORKER_H

#include <QByteArray>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QVector>
#include <memory>

class QTcpSocket;
class QTimer;

// UI 线程写入、worker 线程读取的“最新位置邮箱”：只保留最新坐标，避免事件排队积压
struct MouseMailbox
{
    QMutex mutex;
    double x = 0.5;
    double y = 0.5;
    bool hideCursor = false;
    bool lolCursor = false;
    bool attackCursor = false;
    bool ctrlCursor = false;
    bool hasPending = false;
    bool flushScheduled = false;
};

// socket I/O 的 worker，整个生命周期都活在子线程里，
// 这样 waitForConnected() / write() 都不会阻塞 UI 线程
class MouseWorker final : public QObject
{
    Q_OBJECT

public:
    enum ProbeFailure
    {
        ProbeConnectFailed = 0,
        ProbePingTimeout = 1,
    };

    explicit MouseWorker(std::shared_ptr<MouseMailbox> mailbox, QObject *parent = nullptr);
    ~MouseWorker() override;

    // 只能在 worker 线程调用：发送 count 次只读 PING 并收集 RTT（纳秒），失败时写入 error
    void runLoopbackProbe(int count, int timeoutMs, QVector<qint64> *rttNs, QString *error);

public slots:
    // 连接 PC 本地转发端口并做一次 PING/PONG 握手；成功后进入 stream 状态
    void probe(quint16 port);
    void flushLatest();
    void sendActivity();
    void closeSocket();

signals:
    void foregroundPackageChanged(const QString &packageName);
    void loopbackProbeReplied();
    void probeSucceeded();
    void probeFailed(int reason);
    void connectionLost();

private:
    void onReadyRead();
    void onDisconnected();
    void onHandshakeTimeout();
    void startStreaming();
    void sendPos(double x, double y, bool hideCursor, bool lolCursor, bool attackCursor, bool ctrlCursor);
    void writePacket(double x, double y, quint32 flags);
    void sendHeartbeat();

    std::shared_ptr<MouseMailbox> m_mailbox;
    QTimer *m_heartbeatTimer = nullptr;
    QTimer *m_handshakeTimer = nullptr;
    QTcpSocket *m_socket = nullptr;
    QByteArray m_readBuffer;
    QString m_lastForegroundPackage;
    bool m_handshakePending = false;
    quint32 m_handshakeSeq = 0;
    quint32 m_nextHandshakeSeq = 0;
    bool m_streaming = false;
    bool m_probeWaiting = false;
    quint32 m_probeExpectedSeq = 0;
    qint64 m_probeReplyNs = -1;
};

#endif //MOUSEWORKER_H
