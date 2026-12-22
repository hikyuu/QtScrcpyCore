#include "touchmanager.h"
#include "controlmsg.h"
#include "input.h"
#include <QDebug>

TouchManager::TouchManager(Controller *controller, QObject *parent)
    : QObject(parent), m_controller(controller)
{
    m_touchSlots.reserve(MAX_TOUCH_POINTS);
}

void TouchManager::updateSize(const QSize &frameSize)
{
    m_frameSize = frameSize;
}

int TouchManager::attachTouchID(int key)
{
    // 同一个 key 重复按下时复用已占用的槽位，避免一个 key 泄漏多个 pointer id
    if (key != 0 && key != Qt::Key_unknown) {
        for (int i = 0; i < m_touchSlots.size(); ++i) {
            if (m_touchSlots[i].used && m_touchSlots[i].key == key) {
                return i;
            }
        }
    }

    int index = -1;
    for (int i = 0; i < m_touchSlots.size(); ++i) {
        if (!m_touchSlots[i].used) {
            index = i;
            break;
        }
    }

    if (index < 0) {
        if (m_touchSlots.size() >= MAX_TOUCH_POINTS) {
            qWarning() << "TouchManager: touch slots exhausted, key:" << key;
            return -1;
        }
        index = m_touchSlots.size();
        m_touchSlots.append(TouchSlot());
    }

    TouchSlot &slot = m_touchSlots[index];
    slot.used = true;
    slot.down = false;
    slot.key = key;
    slot.generation++;
    slot.lastPos = QPointF();
    return index;
}

void TouchManager::detachTouchID(int key)
{
    if (key == 0 || key == Qt::Key_unknown) {
        return;
    }
    for (int i = 0; i < m_touchSlots.size(); ++i) {
        if (m_touchSlots[i].used && m_touchSlots[i].key == key) {
            detachIndexID(i);
            return;
        }
    }
}

void TouchManager::detachIndexID(int i)
{
    if (i < 0 || i >= m_touchSlots.size()) {
        return;
    }
    TouchSlot &slot = m_touchSlots[i];
    if (!slot.used) {
        return;
    }
    // 释放绑定前若仍处于按下状态，必须先补发 UP，防止系统侧 pointer index 悬挂
    if (slot.down) {
        sendTouchUpEvent(i, slot.lastPos);
    }
    slot.used = false;
    slot.down = false;
    slot.key = 0;
    slot.lastPos = QPointF();
    slot.generation++;
}

int TouchManager::getTouchID(int key) const
{
    if (key == 0 || key == Qt::Key_unknown) {
        return -1;
    }
    for (int i = 0; i < m_touchSlots.size(); ++i) {
        if (m_touchSlots[i].used && m_touchSlots[i].key == key) {
            return i;
        }
    }
    return -1;
}

void TouchManager::sendTouchDownEvent(int id, QPointF pos)
{
    sendTouchEvent(id, pos, AMOTION_EVENT_ACTION_DOWN);
}

void TouchManager::sendTouchMoveEvent(int id, QPointF pos)
{
    sendTouchEvent(id, pos, AMOTION_EVENT_ACTION_MOVE);
}

void TouchManager::sendTouchUpEvent(int id, QPointF pos)
{
    sendTouchEvent(id, pos, AMOTION_EVENT_ACTION_UP);
}

void TouchManager::sendTouchEvent(int id, QPointF pos, AndroidMotioneventAction action)
{
    if (!m_controller) {
        qWarning() << "TouchManager: Controller is null";
        return;
    }
    if (id < 0 || id >= m_touchSlots.size() || !m_touchSlots[id].used) {
        qWarning() << "TouchManager: invalid touch slot" << id;
        return;
    }

    TouchSlot &slot = m_touchSlots[id];
    if (action == AMOTION_EVENT_ACTION_DOWN) {
        if (slot.down) {
            // 同一个 pointer id 未 UP 又收到 DOWN：先补发 UP，避免旧按下状态泄漏
            sendRawTouchEvent(id, slot.lastPos, AMOTION_EVENT_ACTION_UP);
        }
        slot.generation++;
        slot.down = true;
        slot.lastPos = pos;
        sendRawTouchEvent(id, pos, AMOTION_EVENT_ACTION_DOWN);
    } else if (action == AMOTION_EVENT_ACTION_MOVE) {
        if (!slot.down) {
            return;
        }
        slot.lastPos = pos;
        sendRawTouchEvent(id, pos, AMOTION_EVENT_ACTION_MOVE);
    } else if (action == AMOTION_EVENT_ACTION_UP) {
        if (!slot.down) {
            return;
        }
        slot.down = false;
        slot.generation++;
        slot.lastPos = pos;
        sendRawTouchEvent(id, pos, AMOTION_EVENT_ACTION_UP);
    }
}

void TouchManager::sendRawTouchEvent(int id, QPointF pos, AndroidMotioneventAction action)
{
    ControlMsg *msg = new ControlMsg(ControlMsg::CMT_INJECT_TOUCH);
    if (!msg) {
        qWarning() << "TouchManager: Failed to create ControlMsg";
        return;
    }

    const QPointF absPos = calcFrameAbsolutePos(pos);
    const QRect position(static_cast<int>(absPos.x()), static_cast<int>(absPos.y()), m_frameSize.width(), m_frameSize.height());

    const float pressure = (action == AMOTION_EVENT_ACTION_DOWN) ? 1.0f : 0.0f;
    msg->setInjectTouchMsgData(
        static_cast<quint64>(id),
        action,
        static_cast<AndroidMotioneventButtons>(0),
        static_cast<AndroidMotioneventButtons>(0),
        position,
        pressure
    );
    m_controller->postControlMsg(msg);
}

QPointF TouchManager::calcFrameAbsolutePos(QPointF relativePos)
{
    return QPointF(relativePos.x() * m_frameSize.width(), relativePos.y() * m_frameSize.height());
}

void TouchManager::resetTouchID(int id, int key)
{
    if (id < 0 || id >= m_touchSlots.size() || !m_touchSlots[id].used) {
        return;
    }
    m_touchSlots[id].key = key;
}

void TouchManager::releaseAll()
{
    for (int i = 0; i < m_touchSlots.size(); ++i) {
        TouchSlot &slot = m_touchSlots[i];
        if (!slot.used) {
            continue;
        }
        if (slot.down) {
            sendTouchUpEvent(i, slot.lastPos);
        }
        slot.used = false;
        slot.down = false;
        slot.key = 0;
        slot.lastPos = QPointF();
        slot.generation++;
    }
}

bool TouchManager::releaseTouch(int id, quint64 generation)
{
    if (!isTouchActive(id, generation)) {
        return false;
    }
    const QPointF lastPos = m_touchSlots[id].lastPos;
    sendTouchUpEvent(id, lastPos);
    detachIndexID(id);
    return true;
}

quint64 TouchManager::touchGeneration(int id) const
{
    if (id < 0 || id >= m_touchSlots.size() || !m_touchSlots[id].used) {
        return 0;
    }
    return m_touchSlots[id].generation;
}

bool TouchManager::isTouchActive(int id, quint64 generation) const
{
    if (id < 0 || id >= m_touchSlots.size() || !m_touchSlots[id].used) {
        return false;
    }
    const TouchSlot &slot = m_touchSlots[id];
    return generation != 0 && slot.generation == generation;
}
