
#ifndef CONTROLLER_H
#define CONTROLLER_H

#include <QObject>
#include <QPointer>

#include "inputconvertbase.h"

class QTcpSocket;
class Receiver;
class InputConvertBase;
class DeviceMsg;
class Controller : public QObject
{
    Q_OBJECT
public:
    Controller(std::function<qint64(const QByteArray&)> sendData, QString gameScript = "", QObject *parent = Q_NULLPTR);
    virtual ~Controller();

    void postControlMsg(ControlMsg *controlMsg);
    void recvDeviceMsg(DeviceMsg *deviceMsg);
    void test(QRect rc);

    void updateScript(const QString &gameScript = "");
    void setGameMapEnabled(bool enabled);
    bool isCurrentCustomKeymap() const;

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
    void keyboard(void *pVoid) const;

signals:
    void grabCursor(bool grab);
    void mouseCursorHided(bool hide);
    void mouseCursorStyleChanged(bool lolCursor);
    void mouseCursorAttackChanged(bool active);

protected:
    bool event(QEvent *event);

private:
    bool sendControl(const QByteArray &buffer);
    void postKeyCodeClick(AndroidKeycode keycode);

private:
    QPointer<Receiver> m_receiver;
    QPointer<InputConvertBase> m_inputConvert;
    QSize m_deviceSize;   // 设备物理分辨率(长边×短边)，探测后缓存
    std::function<qint64(const QByteArray&)> m_sendData = Q_NULLPTR;

};

#endif // CONTROLLER_H
