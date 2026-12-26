#ifndef MOUSE_H
#define MOUSE_H

#include "QtScrcpyCoreDef.h"
#include "adbprocess.h"
#include "cursorstate.h"
#include <QApplication>
#include <QByteArray>
#include <QDateTime>
#include <QHostAddress>
#include <QMutex>
#include <QPoint>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <controller.h>
#include <iostream>
#include <memory>

// UI 线程写入、worker 线程读取的“最新位置邮箱”：只保留最新坐标，避免事件排队积压
struct MouseMailbox
{
    QMutex mutex;
    double x = 0.5;
    double y = 0.5;
    bool hideCursor = false;
    bool lolCursor = false;
    bool attackCursor = false;
    bool hasPending = false;
    bool flushScheduled = false;
};

// socket I/O 的 worker，整个生命周期都活在子线程里，
// 这样 waitForConnected() / write() 都不会阻塞 UI 线程
class MouseWorker final : public QObject
{
    Q_OBJECT

public:
    explicit MouseWorker(std::shared_ptr<MouseMailbox> mailbox, QObject *parent = nullptr);
    ~MouseWorker() override;

    // 只能在 worker 线程调用：发送 count 次只读 PING 并收集 RTT（纳秒），失败时写入 error
    void runLoopbackProbe(int count, int timeoutMs, QVector<qint64> *rttNs, QString *error);

public slots:
    void connectToServer();
    void flushLatest();
    void closeSocket();

signals:
    void foregroundPackageChanged(const QString &packageName);
    void loopbackProbeReplied();

private:
    void onReadyRead();
    void sendPos(double x, double y, bool hideCursor, bool lolCursor, bool attackCursor);
    void writePacket(double x, double y, quint32 flags);
    void sendHeartbeat();

    std::shared_ptr<MouseMailbox> m_mailbox;
    QTimer *m_heartbeatTimer = nullptr;
    QTcpSocket *m_socket = nullptr;
    QByteArray m_readBuffer;
    QString m_lastForegroundPackage;
    bool m_probeWaiting = false;
    quint32 m_probeExpectedSeq = 0;
    qint64 m_probeReplyNs = -1;
};

// 生产环境的 CursorHost 适配器：用 QApplication::activeWindow() 判断是否存在活动窗口
class QtWindowCursorHost : public CursorHost
{
public:
    bool hasActiveWindow() const override;
};

class Mouse final : public QObject
{
    Q_OBJECT

    qsc::AdbProcess m_workProcess;
    QString m_serial;
    // 光标状态唯一所有者（隐藏/样式/普攻/最近归一化坐标与尺寸），格式转换与不变量在 CursorState 内
    QtWindowCursorHost m_cursorHost;
    CursorState m_cursor;

    std::shared_ptr<MouseMailbox> m_mailbox;
    QThread m_workerThread;
    MouseWorker *m_worker = nullptr;

    void enqueueFrame(const CursorFrame &frame);

public:
    Mouse(QObject *parent, qsc::DeviceParams params);
    ~Mouse() override;
    void stopCapture();
    // 通过 mouse-cursor 通道执行只读 ping/pong 回环（设备端不写剪贴板、不移动指针）
    bool runLoopbackProbe(int count, int timeoutMs, QVector<qint64> *rttNs, QString *error);

signals:
    void onMouseStop();
    void foregroundPackageChanged(const QString &packageName);
    // 跨线程事件驱动发送：坐标通过 m_mailbox 传递，只保留最新值；worker 忙时自动合并，不会排队堆积
    void requestConnect();
    void requestFlush();
    void requestClose();

public slots:
    void onMouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize);
    void onHideMouseCursor(bool hide);
    void onCursorStyleChanged(bool lolCursor);
    void onAttackCursorChanged(bool active);
    void onAdbProcessResult(qsc::AdbProcess::ADB_EXEC_RESULT processResult);
    bool disableTunnelForward();
};

#endif //MOUSE_H