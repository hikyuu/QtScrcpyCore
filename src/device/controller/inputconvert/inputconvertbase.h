#ifndef INPUTCONVERTBASE_H
#define INPUTCONVERTBASE_H

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QWheelEvent>
#include <Windows.h>

#include "controlmsg.h"

class Controller;
class KeyMap;
class InputConvertBase : public QObject
{
    Q_OBJECT
public:
    InputConvertBase(Controller *controller);
    virtual ~InputConvertBase();

    // the frame size may be different from the real device size, so we need the size
    // to which the absolute position apply, to scale it accordingly
    virtual void mouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize) = 0;
    virtual void rawMouseEvent(int dx, int dy, DWORD buttons) = 0;
    virtual void activated(bool isActive)  = 0;
    virtual void prepareToDelete() = 0;
    virtual void wheelEvent(const QWheelEvent *from, const QSize &frameSize, const QSize &showSize) = 0;
    virtual void keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize) = 0;
    virtual bool isCurrentCustomKeymap()
    {
        return false;
    }

    // 当前转换器持有的已解析键位脚本（只读，生命周期与转换器一致）；
    // 未启用自定义键位映射的转换器返回 nullptr。
    virtual const KeyMap *keyMap() const
    {
        return nullptr;
    }

    // 当前转换器是否真正需要系统级 raw mouse 输入（用于 UI 侧过滤 WM_INPUT）
    virtual bool needsRawMouseInput()
    {
        return false;
    }

    // 设备物理分辨率(长边×短边)：连接设备时由 Device 注入，
    // 用于让鼠标移动灵敏度与视频编码分辨率(max_size)解耦
    virtual void setMouseMoveRefSize(const QSize &size)
    {
        Q_UNUSED(size);
    }

    // 自动按前台应用切换脚本时使用：启用/关闭自定义键位映射
    virtual void setGameMapEnabled(bool enabled)
    {
        Q_UNUSED(enabled);
    }

signals:
    void grabCursor(bool grab);

protected:
    void sendControlMsg(ControlMsg *msg);

    QPointer<Controller> m_controller;
    // Qt reports repeated events as a boolean, but Android expects the actual
    // number of repetitions. This variable keeps track of the count.
    unsigned m_repeat = 0;
};

#endif // INPUTCONVERTBASE_H
