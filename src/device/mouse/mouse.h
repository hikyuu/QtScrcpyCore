#ifndef MOUSE_H
#define MOUSE_H

#include "QtScrcpyCoreDef.h"
#include "adbprocess.h"
#include <QApplication>
#include <QByteArray>
#include <QDateTime>
#include <QHostAddress>
#include <QMutex>
#include <QPoint>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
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
    bool gameMap = false;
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

public slots:
    void connectToServer();
    void flushLatest();
    void closeSocket();

signals:
    void foregroundPackageChanged(const QString &packageName);

private:
    void onReadyRead();
    void sendPos(double x, double y, bool gameMap, bool lolCursor, bool attackCursor);
    void writePacket(double x, double y, quint32 flags);
    void sendHeartbeat();

    std::shared_ptr<MouseMailbox> m_mailbox;
    QTimer *m_heartbeatTimer = nullptr;
    QTcpSocket *m_socket = nullptr;
    QByteArray m_readBuffer;
    QString m_lastForegroundPackage;
};

class Mouse final : public QObject
{
    Q_OBJECT

    qsc::AdbProcess m_workProcess;
    QString m_serial;
    //true为hide,false为show
    bool m_hideMouseCursor = false;
    // 当前脚本在自定义映射模式下是否使用 LOL 端游指针样式
    bool m_lolCursorStyle = false;
    // 当前是否处于普通攻击状态（普攻键按住 / 方位键拖动）
    bool m_attackCursorActive = false;
    // 最近一次鼠标归一化坐标：非隐藏模式下指针样式/普攻状态变化时用它原地刷新样式
    double m_lastNx = 0.5;
    double m_lastNy = 0.5;
    QSize m_frameSize;
    QSize m_showSize;

    std::shared_ptr<MouseMailbox> m_mailbox;
    QThread m_workerThread;
    MouseWorker *m_worker = nullptr;

    void enqueuePos(double nx, double ny, bool gameMap, bool lolCursor, bool attackCursor);

public:
    Mouse(QObject *parent, qsc::DeviceParams params);
    ~Mouse() override;
    void stopCapture();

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