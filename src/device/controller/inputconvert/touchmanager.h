#ifndef TOUCHMANAGER_H
#define TOUCHMANAGER_H

#include <QObject>
#include <QPointF>
#include <QRect>
#include <QSize>
#include <QVector>

#include "input.h"

// 触摸注入的底层出口：TouchManager 只负责槽位/代际号/坐标缩放等语义，
// 事件最终发往哪里由 TouchSink 的实现决定（生产实现见 ControllerTouchSink）。
class TouchSink
{
public:
    virtual ~TouchSink() {}

    virtual void injectTouch(quint64 id,
                             AndroidMotioneventAction action,
                             const QRect &position,
                             float pressure) = 0;
};

// 游戏输入层唯一的触摸注入模块。对外只暴露基于句柄的操作；
// 槽位表、代际号、按下/抬起状态、坐标缩放及防 pointer 泄漏语义都封装在内部。
class TouchManager : public QObject
{
    Q_OBJECT
public:
    struct TouchHandle
    {
        int key = 0;
        int id = -1;
        quint64 generation = 0;
        bool valid() const { return id >= 0 && generation != 0; }
    };

    explicit TouchManager(TouchSink *sink, QObject *parent = nullptr);

    void updateSize(const QSize &frameSize);

    TouchHandle begin(int key, const QPointF &pos);
    void move(const TouchHandle &h, const QPointF &pos);
    void end(const TouchHandle &h, const QPointF &pos);
    bool endActive(const TouchHandle &h);
    bool isActive(const TouchHandle &h) const;
    TouchHandle handleForKey(int key) const;

    void releaseAll();

    enum { MAX_TOUCH_POINTS = 10 };

private:
    struct TouchSlot
    {
        bool used = false;
        bool down = false;
        int key = 0;
        quint64 generation = 0;
        QPointF lastPos;
    };

    int findSlotForKey(int key) const;
    int attachSlot(int key);
    void detachSlot(int index);
    void sendTouchEvent(int id, const QPointF &pos, AndroidMotioneventAction action);
    void sendRawTouchEvent(int id, const QPointF &pos, AndroidMotioneventAction action);
    QPointF calcFrameAbsolutePos(const QPointF &relativePos) const;

    TouchSink *m_sink = nullptr;
    QSize m_frameSize;
    QVector<TouchSlot> m_touchSlots;
};

#endif // TOUCHMANAGER_H
