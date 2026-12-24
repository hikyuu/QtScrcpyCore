
#ifndef CONTROLLER_H
#define CONTROLLER_H

#include <QByteArray>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QQueue>

#include "inputconvertbase.h"

class QTcpSocket;
class QThread;
class Receiver;
class InputConvertBase;
class DeviceMsg;
class ControlMsg;

// 控制 socket 的读写都放在这个对象所在的工作线程执行：
// 高频输入产生的 ControlMsg 不再回到 GUI 线程序列化/写 socket，
// 避免与视频渲染、界面事件争抢 GUI 事件循环。
class ControlChannel : public QObject
{
    Q_OBJECT
public:
    explicit ControlChannel(QObject *parent = Q_NULLPTR);
    ~ControlChannel();

    // 任意线程可调用：按调用顺序入队，由工作线程批量序列化并写出
    void post(ControlMsg *msg);

    // 以下成员只能在 ControlChannel 所属的工作线程调用
    void adoptSocket(QTcpSocket *socket);
    void closeSocket();
    void dispose();
    void drainQueue();

signals:
    void bytesReceived(const QByteArray &data);

private:
    void onReadyRead();
    void destroySocket();
    void clearQueue();

    QMutex m_mutex;
    QQueue<ControlMsg *> m_queue;
    bool m_drainScheduled = false;
    QTcpSocket *m_socket = Q_NULLPTR; // 仅工作线程访问
};

class Controller : public QObject
{
    Q_OBJECT
public:
    Controller(QString gameScript = "", QObject *parent = Q_NULLPTR);
    virtual ~Controller();

    void postControlMsg(ControlMsg *controlMsg);
    void recvDeviceMsg(DeviceMsg *deviceMsg);
    // 接管 Server 建立的控制 socket，并把它移动到控制线程
    void attachControlSocket(QTcpSocket *socket);
    void closeControlSocket();
    void test(QRect rc);

    void updateScript(const QString &gameScript = "");
    void setGameMapEnabled(bool enabled);
    bool isCurrentCustomKeymap() const;
    bool needsRawMouseInput() const;
    const KeyMap *keyMap() const;

    // 设备物理分辨率(长边×短边)，连接设备时由 Device 注入，
    // 用于解耦鼠标灵敏度与视频编码分辨率(max_size)
    void setDeviceSize(const QSize &size);

    void postGoBack();
    void postGoHome();
    void postGoMenu();
    void postAppSwitch();
    void postPower();
    void postVolumeUp();
    void postVolumeDown();
    void copy();
    void cut();
    void expandNotificationPanel();
    void collapsePanel();
    void setScreenPowerMode(ControlMsg::ScreenPowerMode mode);

    // for input convert
    void mouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize);
    void wheelEvent(const QWheelEvent *from, const QSize &frameSize, const QSize &showSize);
    void keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize);
    void rawMouseEvent(int dx, int dy, DWORD buttons);
    void activated(bool isActive);
    // turn the screen on if it was off, press BACK otherwise
    // If the screen is off, it is turned on only on down
    void postBackOrScreenOn(bool down);
    void requestDeviceClipboard();
    void getDeviceClipboard(bool cut = false);
    void setDeviceClipboard(bool pause = true);
    void clipboardPaste();
    void postTextInput(QString &text);

signals:
    void grabCursor(bool grab);
    void mouseCursorHided(bool hide);
    void mouseCursorStyleChanged(bool lolCursor);
    void mouseCursorAttackChanged(bool active);
    // 当前键位脚本被替换/即将失效（转换器重建或销毁）时发出
    void keyMapChanged();

private:
    void postKeyCodeClick(AndroidKeycode keycode);
    void onControlBytesReceived(const QByteArray &data);

private:
    QPointer<Receiver> m_receiver;
    QPointer<InputConvertBase> m_inputConvert;
    QSize m_deviceSize;   // 设备物理分辨率(长边×短边)，探测后缓存
    QThread *m_controlThread = Q_NULLPTR;
    ControlChannel *m_controlChannel = Q_NULLPTR;
    QByteArray m_controlReadBuffer;

};

#endif // CONTROLLER_H
