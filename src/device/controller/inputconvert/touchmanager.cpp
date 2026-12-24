#include "touchmanager.h"

#include <QDebug>

TouchManager::TouchManager(TouchSink *sink, QObject *parent)
    : QObject(parent), m_sink(sink)
{
    m_touchSlots.reserve(MAX_TOUCH_POINTS);
}

void TouchManager::updateSize(const QSize &frameSize)
{
    m_frameSize = frameSize;
}

int TouchManager::findSlotForKey(int key) const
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

int TouchManager::attachSlot(int key)
{
    // 同一个 key 重复按下时复用已占用的槽位，避免一个 key 泄漏多个 pointer id
    const int existing = findSlotForKey(key);
    if (existing >= 0) {
        return existing;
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

void TouchManager::detachSlot(int i)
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
        sendTouchEvent(i, slot.lastPos, AMOTION_EVENT_ACTION_UP);
    }
    slot.used = false;
    slot.down = false;
    slot.key = 0;
    slot.lastPos = QPointF();
    slot.generation++;
}

TouchManager::TouchHandle TouchManager::begin(int key, const QPointF &pos)
{
    TouchHandle h;
    h.key = key;
    h.id = attachSlot(key);
    if (h.id < 0) {
        return h;
    }
    sendTouchEvent(h.id, pos, AMOTION_EVENT_ACTION_DOWN);
    h.generation = m_touchSlots[h.id].generation;
    return h;
}

void TouchManager::move(const TouchHandle &h, const QPointF &pos)
{
    if (!isActive(h)) {
        return;
    }
    sendTouchEvent(h.id, pos, AMOTION_EVENT_ACTION_MOVE);
}

void TouchManager::end(const TouchHandle &h, const QPointF &pos)
{
    if (!isActive(h)) {
        return;
    }
    sendTouchEvent(h.id, pos, AMOTION_EVENT_ACTION_UP);
    detachSlot(h.id);
}

bool TouchManager::endActive(const TouchHandle &h)
{
    if (!isActive(h)) {
        return false;
    }
    const QPointF lastPos = m_touchSlots[h.id].lastPos;
    sendTouchEvent(h.id, lastPos, AMOTION_EVENT_ACTION_UP);
    detachSlot(h.id);
    return true;
}

bool TouchManager::isActive(const TouchHandle &h) const
{
    if (!h.valid() || h.id >= m_touchSlots.size()) {
        return false;
    }
    const TouchSlot &slot = m_touchSlots[h.id];
    return slot.used && slot.generation == h.generation;
}

TouchManager::TouchHandle TouchManager::handleForKey(int key) const
{
    TouchHandle h;
    h.key = key;
    const int id = findSlotForKey(key);
    if (id < 0) {
        return h;
    }
    h.generation = m_touchSlots[id].generation;
    if (h.generation == 0) {
        return h;
    }
    h.id = id;
    return h;
}

void TouchManager::sendTouchEvent(int id, const QPointF &pos, AndroidMotioneventAction action)
{
    if (!m_sink) {
        qWarning() << "TouchManager: Touch sink is null";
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

void TouchManager::sendRawTouchEvent(int id, const QPointF &pos, AndroidMotioneventAction action)
{
    if (!m_sink) {
        return;
    }

    const QPointF absPos = calcFrameAbsolutePos(pos);
    const QRect position(static_cast<int>(absPos.x()), static_cast<int>(absPos.y()), m_frameSize.width(), m_frameSize.height());

    const float pressure = (action == AMOTION_EVENT_ACTION_DOWN) ? 1.0f : 0.0f;
    m_sink->injectTouch(static_cast<quint64>(id), action, position, pressure);
}

QPointF TouchManager::calcFrameAbsolutePos(const QPointF &relativePos) const
{
    return QPointF(relativePos.x() * m_frameSize.width(), relativePos.y() * m_frameSize.height());
}

void TouchManager::releaseAll()
{
    for (int i = 0; i < m_touchSlots.size(); ++i) {
        TouchSlot &slot = m_touchSlots[i];
        if (!slot.used) {
            continue;
        }
        if (slot.down) {
            sendTouchEvent(i, slot.lastPos, AMOTION_EVENT_ACTION_UP);
        }
        slot.used = false;
        slot.down = false;
        slot.key = 0;
        slot.lastPos = QPointF();
        slot.generation++;
    }
}
