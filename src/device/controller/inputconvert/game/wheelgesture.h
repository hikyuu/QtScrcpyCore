#ifndef WHEELGESTURE_H
#define WHEELGESTURE_H

#include <QPointF>
#include <QQueue>
#include <QTimer>
#include <QList>

#include "game/gameinputsession.h"

class QWheelEvent;

// 游戏模式滚轮手势：
// - 自定义键位（非指针模式）：在固定坐标执行一次滚动点击
// - 指针模式：按光标位置执行视野缩放/滚动，或 Alt+滚轮双指缩放
// 拥有滚轮延迟拖拽队列及其定时器。
class WheelGesture
{
public:
    explicit WheelGesture(GameInputSession &session);
    ~WheelGesture();

    void handleWheel(const QWheelEvent *from, bool pointerMode);
    void cancel();

private:
    struct WheelDragData
    {
        int pressKey = 0;
        QPointF startPos;
        QPointF currentPos;
        QQueue<QPointF> queuePos;
    };

    struct WheelDelayData
    {
        QPointF startPos;
        QPointF currentPos;
        QPointF endPos;
        QPointF zoomPos;
        QList<WheelDragData> dragData;
        QQueue<QPointF> queuePos;
        int stepTime = 0;
        int pressKey = 0;
        bool wheeling = false;
        int wheelDelayUpTime = 200;
    };

    void onWheelScrollTimer();
    void onWheelUpTimer();

    GameInputSession &m_session;
    WheelDelayData m_wheelDelayData;
    QTimer m_scrollTimer;
    QTimer m_upTimer;
};

#endif // WHEELGESTURE_H
