#ifndef TOUCHMANAGER_H
#define TOUCHMANAGER_H

#include <QObject>
#include <QPointF>
#include <QSize>
#include <QVector>
#include "input.h"
#include "controller.h"

class Controller;

class TouchManager : public QObject
{
    Q_OBJECT
public:
    explicit TouchManager(Controller *controller, QObject *parent = nullptr);

    void updateSize(const QSize &frameSize);

    int attachTouchID(int key);
    void detachTouchID(int key);
    void detachIndexID(int index);
    int getTouchID(int key) const;

    void sendTouchDownEvent(int id, QPointF pos);
    void sendTouchMoveEvent(int id, QPointF pos);
    void sendTouchUpEvent(int id, QPointF pos);
    void resetTouchID(int id, int key); // 解绑/重置touchID
    void releaseAll();
    bool releaseTouch(int id, quint64 generation);

    quint64 touchGeneration(int id) const;
    bool isTouchActive(int id, quint64 generation) const;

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

    void sendTouchEvent(int id, QPointF pos, AndroidMotioneventAction action);
    void sendRawTouchEvent(int id, QPointF pos, AndroidMotioneventAction action);
    QPointF calcFrameAbsolutePos(QPointF relativePos);

    Controller *m_controller;
    QSize m_frameSize;
    QVector<TouchSlot> m_touchSlots;
};

#endif // TOUCHMANAGER_H
