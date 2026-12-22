#include "touchinjectoradapter.h"

#include <QDebug>

#include "touchmanager.h"

TouchInjectorAdapter::TouchInjectorAdapter(TouchManager *touchManager, QObject *parent)
    : QObject(parent), m_touchManager(touchManager)
{
}

TouchInjectorAdapter::TouchHandle TouchInjectorAdapter::begin(int key, const QPointF &pos)
{
    TouchHandle h;
    h.key = key;
    if (!m_touchManager) {
        return h;
    }
    h.id = m_touchManager->attachTouchID(key);
    if (h.id < 0) {
        return h;
    }
    m_touchManager->sendTouchDownEvent(h.id, pos);
    h.generation = m_touchManager->touchGeneration(h.id);
    return h;
}

void TouchInjectorAdapter::move(const TouchHandle &h, const QPointF &pos)
{
    if (!m_touchManager || !isActive(h)) {
        return;
    }
    m_touchManager->sendTouchMoveEvent(h.id, pos);
}

void TouchInjectorAdapter::end(const TouchHandle &h, const QPointF &pos)
{
    if (!m_touchManager || !isActive(h)) {
        return;
    }
    m_touchManager->sendTouchUpEvent(h.id, pos);
    m_touchManager->detachIndexID(h.id);
}

bool TouchInjectorAdapter::endActive(const TouchHandle &h)
{
    if (!m_touchManager || !isActive(h)) {
        return false;
    }
    return m_touchManager->releaseTouch(h.id, h.generation);
}

bool TouchInjectorAdapter::isActive(const TouchHandle &h) const
{
    if (!m_touchManager || !h.valid()) {
        return false;
    }
    return m_touchManager->isTouchActive(h.id, h.generation);
}

int TouchInjectorAdapter::idForKey(int key) const
{
    if (!m_touchManager) {
        return -1;
    }
    return m_touchManager->getTouchID(key);
}

int TouchInjectorAdapter::attachIdForKey(int key)
{
    if (!m_touchManager) {
        return -1;
    }
    return m_touchManager->attachTouchID(key);
}

void TouchInjectorAdapter::endByKey(int key, const QPointF &pos)
{
    if (!m_touchManager) {
        return;
    }
    const int id = m_touchManager->getTouchID(key);
    if (id < 0) {
        return;
    }
    m_touchManager->sendTouchUpEvent(id, pos);
    m_touchManager->detachIndexID(id);
}

TouchInjectorAdapter::TouchHandle TouchInjectorAdapter::handleForKey(int key) const
{
    TouchHandle h;
    h.key = key;
    if (!m_touchManager) {
        return h;
    }
    h.id = m_touchManager->getTouchID(key);
    if (h.id < 0) {
        h.id = -1;
        return h;
    }
    h.generation = m_touchManager->touchGeneration(h.id);
    if (h.generation == 0) {
        h.id = -1;
    }
    return h;
}

TouchInjectorAdapter::TouchHandle TouchInjectorAdapter::handleForId(int id) const
{
    TouchHandle h;
    if (!m_touchManager || id < 0) {
        return h;
    }
    const quint64 generation = m_touchManager->touchGeneration(id);
    if (generation == 0) {
        return h;
    }
    h.id = id;
    h.generation = generation;
    return h;
}

void TouchInjectorAdapter::detachByKey(int key)
{
    if (!m_touchManager) {
        return;
    }
    // detachTouchID will automatically send UP if the touch is still down.
    m_touchManager->detachTouchID(key);
}

void TouchInjectorAdapter::downId(int id, const QPointF &pos)
{
    if (!m_touchManager || id < 0) {
        return;
    }
    m_touchManager->sendTouchDownEvent(id, pos);
}

void TouchInjectorAdapter::moveId(int id, const QPointF &pos)
{
    if (!m_touchManager || id < 0) {
        return;
    }
    m_touchManager->sendTouchMoveEvent(id, pos);
}

void TouchInjectorAdapter::upId(int id, const QPointF &pos)
{
    if (!m_touchManager || id < 0) {
        return;
    }
    m_touchManager->sendTouchUpEvent(id, pos);
}

void TouchInjectorAdapter::detachId(int id)
{
    if (!m_touchManager || id < 0) {
        return;
    }
    // detachIndexID will automatically send UP if the touch is still down.
    m_touchManager->detachIndexID(id);
}

void TouchInjectorAdapter::resetId(int id, int newKey)
{
    if (!m_touchManager || id < 0) {
        return;
    }
    m_touchManager->resetTouchID(id, newKey);
}
