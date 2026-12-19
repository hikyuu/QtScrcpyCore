#ifndef MOUSE_H
#define MOUSE_H

#include "QtScrcpyCoreDef.h"
#include "adbprocess.h"
#include <QApplication>
#include <QDateTime>
#include <QHostAddress>
#include <QMutex>
#include <QPoint>
#include <QTcpSocket>
#include <QThread>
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

private:
    void sendPos(double x, double y, bool gameMap);

    std::shared_ptr<MouseMailbox> m_mailbox;
    QTcpSocket *m_socket = nullptr;
};

class Mouse final : public QObject
{
    Q_OBJECT

    qsc::AdbProcess m_workProcess;
    QString m_serial;
    //true为hide,false为show
    bool m_hideMouseCursor = false;
    QSize m_frameSize;
    QSize m_showSize;

    std::shared_ptr<MouseMailbox> m_mailbox;
    QThread m_workerThread;
    MouseWorker *m_worker = nullptr;

    void enqueuePos(double nx, double ny, bool gameMap);

public:
    Mouse(QObject *parent, qsc::DeviceParams params);
    ~Mouse() override;
    void stopCapture();

signals:
    void onMouseStop();
    // 跨线程事件驱动发送：坐标通过 m_mailbox 传递，只保留最新值；worker 忙时自动合并，不会排队堆积
    void requestConnect();
    void requestFlush();
    void requestClose();

public slots:
    void onMouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize);
    void onHideMouseCursor(bool hide);
    void onAdbProcessResult(qsc::AdbProcess::ADB_EXEC_RESULT processResult);
    bool disableTunnelForward();
};

#endif //MOUSE_H