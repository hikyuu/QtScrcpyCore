#ifndef MOUSE_H
#define MOUSE_H

#include "QtScrcpyCoreDef.h"
#include "adbprocess.h"
#include <QApplication>
#include <QDateTime>
#include <QHostAddress>
#include <QPoint>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QWidget>
#include <controller.h>
#include <iostream>

// socket I/O 的 worker，整个生命周期都活在子线程里，
// 这样 waitForConnected() / write() 都不会阻塞 UI 线程
class MouseWorker final : public QObject
{
    Q_OBJECT

public:
    explicit MouseWorker(QObject *parent = nullptr);
    ~MouseWorker() override;

public slots:
    void connectToServer();
    void sendPos(double x, double y, bool gameMap);
    void closeSocket();

private:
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
    QElapsedTimer elapsedTimer;

    QThread m_workerThread;
    MouseWorker *m_worker = nullptr;

public:
    Mouse(QObject *parent, qsc::DeviceParams params);
    ~Mouse() override;
    void stopCapture();

signals:
    void onMouseStop();
    // 跨线程投递给 worker，参数必须按值传(不能传 QMouseEvent 指针，排队后会悬垂)
    // x/y 为 [0,1] 归一化坐标，与视频分辨率无关
    void requestConnect();
    void requestSendPos(double x, double y, bool gameMap);
    void requestClose();

public slots:
    void onMouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize);
    void onHideMouseCursor(bool hide);
    void onAdbProcessResult(qsc::AdbProcess::ADB_EXEC_RESULT processResult);
    bool disableTunnelForward();
};

#endif //MOUSE_H