#ifndef MOUSE_H
#define MOUSE_H

#include "QtScrcpyCoreDef.h"
#include "cursorstate.h"
#include "mouseprovisioner.h"
#include "mouseworker.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QSize>
#include <QString>
#include <QThread>
#include <QVector>
#include <memory>

// 生产环境的 CursorHost 适配器：用 QApplication::activeWindow() 判断是否存在活动窗口
class QtWindowCursorHost : public CursorHost
{
public:
    bool hasActiveWindow() const override;
};

class Mouse final : public QObject
{
    Q_OBJECT

public:
    enum ChannelState
    {
        StateStopped = 0,
        StateProbing,
        StatePreparing,
        StateConnected,
        StateError,
        StateIncompatible,
    };
    Q_ENUM(ChannelState)

    Mouse(QObject *parent, qsc::DeviceParams params);
    ~Mouse() override;
    // 设备投屏连接成功后调用：建立端口转发并探测/拉起 mouse-cursor APK
    void start();
    void stopCapture();
    // 通过 mouse-cursor 通道执行只读 ping/pong 回环（设备端不写剪贴板、不移动指针）
    bool runLoopbackProbe(int count, int timeoutMs, QVector<qint64> *rttNs, QString *error);
    ChannelState channelState() const { return m_channelState; }
    // 隐藏光标（准心）模式下的鼠标活动：限频发送活动心跳，让设备端空闲隐藏后可重新显示指针
    void notifyMouseActivity();

public slots:
    void onMouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize);
    void onHideMouseCursor(bool hide);
    void onCursorStyleChanged(bool lolCursor);
    void onAttackCursorChanged(bool active);
    void onCtrlCursorChanged(bool active);

private slots:
    void onProbeFailed(int reason);
    void onProvisionStateChanged(MouseProvisioner::State state, const QString &detail);

signals:
    void onMouseStop();
    void foregroundPackageChanged(const QString &packageName);
    void stateChanged(Mouse::ChannelState state, const QString &detail);
    // 跨线程事件驱动发送：坐标通过 m_mailbox 传递，只保留最新值；worker 忙时自动合并，不会排队堆积
    void requestProbe(quint16 port);
    void requestFlush();
    void requestActivity();

private:
    QString m_serial;
    // 光标状态唯一所有者（隐藏/样式/普攻/Ctrl/最近归一化坐标与尺寸），格式转换与不变量在 CursorState 内
    QtWindowCursorHost m_cursorHost;
    CursorState m_cursor;

    std::shared_ptr<MouseMailbox> m_mailbox;
    QThread m_workerThread;
    MouseWorker *m_worker = nullptr;
    // adb 准备/重试状态机：端口转发、APK 安装授权启动，与 socket worker 解耦
    MouseProvisioner *m_provisioner = nullptr;

    ChannelState m_channelState = StateStopped;
    QString m_stateDetail;
    bool m_active = false;
    QElapsedTimer m_activityThrottle;

    void enqueueFrame(const CursorFrame &frame);
    void setState(ChannelState state, const QString &detail);
};

#endif //MOUSE_H
