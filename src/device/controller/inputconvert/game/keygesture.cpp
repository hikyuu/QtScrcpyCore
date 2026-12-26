#include "keygesture.h"

#include <QDebug>
#include <QKeyEvent>
#include <QRandomGenerator>
#include <QTimer>

#include "attackgesture.h"
#include "gameinputcontext.h"
#include "gameloop.h"
#include "inputconvertgame_utils.h"
#include "mouselookcontroller.h"
#include "pointercontroller.h"
#include "touchslots.h"

KeyGesture::KeyGesture(GameInputSession &session,
                       GameInputContext &context,
                       AttackGesture &attack,
                       PointerController &pointer,
                       MouseLookController &mouseLook,
                       SendKeyCallback sendKey)
    : m_session(session),
      m_context(context),
      m_attack(attack),
      m_pointer(pointer),
      m_mouseLook(mouseLook),
      m_sendKey(std::move(sendKey))
{
}

QTimer *KeyGesture::ensureDragDelayTimer()
{
    if (!m_context.dragDelay().timer) {
        m_context.dragDelay().timer = m_context.createDragDelayTimer();
    }
    return m_context.dragDelay().timer;
}

void KeyGesture::clearDragDelayTimer()
{
    if (m_context.dragDelay().timer) {
        m_context.dragDelay().timer->stop();
        m_context.dragDelay().timer->deleteLater();
        m_context.dragDelay().timer = nullptr;
    }
}

void KeyGesture::processKeyClick(bool clickTwice, const KeyMap::KeyMapNode &node, const QKeyEvent *from)
{
    const int key = from->key();
    if (!clickTwice && m_session.keyMap->moba()) {
        if (QEvent::KeyPress == from->type()) {
            m_attack.beginClickInteraction(key);
        } else if (QEvent::KeyRelease == from->type()) {
            m_attack.endClickInteraction(key);
        }
    }

    if (QEvent::KeyPress == from->type()) {
        QPointF processedPos = generatePos(node.data.click.keyNode.pos, node.data.click.keyNode.radius);
        m_session.touchSlots->record(key, processedPos);
        const auto h = m_session.touchManager->begin(key, processedPos);
        if (clickTwice) {
            m_session.touchManager->end(h, processedPos);
        }
    } else if (QEvent::KeyRelease == from->type()) {
        const QPointF releasePos = m_session.touchSlots->value(key);
        if (clickTwice) {
            const auto h = m_session.touchManager->begin(key, releasePos);
            m_session.touchManager->end(h, releasePos);
        } else {
            m_session.touchManager->end(m_session.touchManager->handleForKey(key), releasePos);
        }
    }
}

void KeyGesture::processKeyClickMulti(const KeyMap::DelayClickNode *nodes, const int count, const double pressTime, const QKeyEvent *from)
{
    if (QEvent::KeyPress != from->type()) {
        return;
    }

    int key = from->key();
    int delay = 0;
    const bool moba = m_session.keyMap->moba();
    const quint64 pauseToken = moba ? m_attack.beginSkillInteraction(key) : 0;
    int maxUpDelay = 0;

    for (int i = 0; i < count; i++) {
        if (nodes[i].delay > 0) {
            delay += QRandomGenerator::global()->bounded(nodes[i].delay, nodes[i].delay + 10);
        }
        const int downDelay = delay;
        QPointF clickPos = generatePos(nodes[i].pos, 0.01);
        if (pressTime > 0) {
            delay += (int)pressTime;
        }
        if (nodes[i].pressTime > 0) {
            qDebug() << "pressTime:" << nodes[i].pressTime;
            delay += nodes[i].pressTime;
        }
        // Don't up it too fast
        delay += QRandomGenerator::global()->bounded(10, 20);
        int upDelay = delay;
        // 单点“快速施法”式映射：保证至少跨过一帧的按压时长，避免被游戏漏识别
        if (moba && count == 1 && pressTime <= 0 && nodes[i].pressTime <= 0 && nodes[i].delay <= 0
            && upDelay - downDelay < 50) {
            upDelay = downDelay + 50;
            delay = upDelay;
        }
        maxUpDelay = qMax(maxUpDelay, upDelay);
        const quint64 epoch = m_session.loop->epoch();

        QTimer::singleShot(downDelay, m_session.receiver, [this, key, clickPos, downDelay, upDelay, epoch]() {
            if (epoch != m_session.loop->epoch()) {
                return;
            }
            const auto h = m_session.touchManager->begin(key, clickPos);
            QTimer::singleShot(upDelay - downDelay, m_session.receiver, [this, h, clickPos]() {
                m_session.touchManager->end(h, clickPos);
            });
        });
    }

    if (moba) {
        QTimer::singleShot(maxUpDelay + 10, m_session.receiver, [this, key, pauseToken]() {
            m_attack.endSkillInteraction(key, pauseToken);
        });
    }
}

void KeyGesture::processKeyDrag(const QPointF &startPos, QPointF endPos, const QKeyEvent *from)
{
    if (QEvent::KeyPress == from->type()) {
        // stop last
        dragStop();
        // start this
        const auto h = m_session.touchManager->begin(from->key(), startPos);
        if (!h.valid()) {
            return;
        }

        SkillDragState &drag = m_context.dragDelay();
        drag.timer = ensureDragDelayTimer();
        drag.pressKey = from->key();
        drag.currentPos = startPos;
        drag.allowUp = true;
        drag.queuePos.clear();
        drag.queueTimer.clear();
        generateCurvedDelayQueue(startPos, endPos, 20, drag.queuePos, drag.queueTimer);
        drag.timer->start();
    }
}

void KeyGesture::startCustomDrag(int key, const QPointF &startPos, const QPointF &endPos, int stepCount)
{
    SkillDragState &drag = m_context.dragDelay();
    drag.timer = ensureDragDelayTimer();
    drag.pressKey = key;
    drag.currentPos = startPos;
    drag.queuePos.clear();
    drag.queueTimer.clear();
    drag.allowUp = true;
    drag.dragDelayUpTime = 0;
    generateCurvedDelayQueue(startPos, endPos, stepCount, drag.queuePos, drag.queueTimer);
    drag.timer->start(0);
}

void KeyGesture::handleDragTimeout()
{
    SkillDragState &drag = m_context.dragDelay();
    if (drag.queuePos.empty()) {
        return;
    }
    const auto h = m_session.touchManager->handleForKey(drag.pressKey);
    drag.currentPos = drag.queuePos.dequeue();
    m_session.touchManager->move(h, drag.currentPos);

    if (drag.queuePos.empty() && drag.allowUp) {
        clearDragDelayTimer();
        const QPointF touchUpPos = drag.currentPos;
        if (!h.valid()) {
            drag.currentPos = QPointF();
            drag.pressKey = 0;
            drag.dragDelayUpTime = 0;
            return;
        }
        QTimer::singleShot(drag.dragDelayUpTime, m_session.receiver, [this, h, touchUpPos]() {
            if (!m_session.touchManager->isActive(h)) {
                return;
            }
            m_session.touchManager->end(h, touchUpPos);
            SkillDragState &d = m_context.dragDelay();
            d.currentPos = QPointF();
            d.pressKey = 0;
            d.dragDelayUpTime = 0;
        });
        return;
    }

    if (!drag.queuePos.empty()) {
        drag.timer->start(drag.queueTimer.dequeue());
    }
}

void KeyGesture::dragStop()
{
    SkillDragState &drag = m_context.dragDelay();
    if (drag.timer && drag.timer->isActive()) {
        clearDragDelayTimer();
        drag.queuePos.clear();
        drag.queueTimer.clear();

        const auto h = m_session.touchManager->handleForKey(drag.pressKey);
        m_session.touchManager->end(h, drag.currentPos);
        drag.currentPos = QPointF();
        drag.pressKey = 0;
    }
}

bool KeyGesture::dragTimerActive() const
{
    const SkillDragState &drag = m_context.dragDelay();
    return drag.timer && drag.timer->isActive();
}

void KeyGesture::cancel()
{
    SkillDragState &drag = m_context.dragDelay();
    if (drag.timer) {
        drag.timer->stop();
    }
    if (drag.pressKey != 0) {
        const auto h = m_session.touchManager->handleForKey(drag.pressKey);
        if (h.valid()) {
            m_session.touchManager->end(h, drag.currentPos);
        }
        drag.currentPos = QPointF();
        drag.pressKey = 0;
        drag.dragDelayUpTime = 0;
        drag.allowUp = true;
    }
    drag.queuePos.clear();
    drag.queueTimer.clear();
}

void KeyGesture::processPressRelease(const KeyMap::KeyMapNode &node, const QKeyEvent *from)
{
    int key = from->key();
    if (QEvent::KeyPress == from->type()) {
        if (node.switchMap) {
            m_pointer.switchMouse(node, true, false);
        }

        QPointF processedPos = generatePos(node.data.pressRelease.pressPos, 0.01);
        const auto h = m_session.touchManager->begin(key, processedPos);
        int delay = QRandomGenerator::global()->bounded(20, 30);
        QTimer::singleShot(delay, m_session.receiver, [this, h, processedPos]() {
            m_session.touchManager->end(h, processedPos);
        });
    } else if (QEvent::KeyRelease == from->type()) {
        QPointF processedPos = generatePos(node.data.pressRelease.releasePos, 0.01);
        const auto h = m_session.touchManager->begin(key, processedPos);
        int delay = QRandomGenerator::global()->bounded(20, 30);
        QTimer::singleShot(delay, m_session.receiver, [this, h, processedPos]() {
            m_session.touchManager->end(h, processedPos);
        });
        if (node.switchMap) {
            m_pointer.switchMouse(node, false, true);
        }
    }
}

void KeyGesture::processRotaryTable(const KeyMap::KeyMapNode &node, const QKeyEvent *from)
{
    int key = Qt::ExtraButton24 + from->key();
    if (m_session.keyMap->mouseMove()) {
        if (QEvent::KeyPress == from->type()) {
            int delay = node.data.rotaryTable.delay;
            QPointF pos = generatePos(node.data.rotaryTable.keyNode.pos, node.data.rotaryTable.keyNode.radius);
            m_session.touchSlots->record(key, pos);
            const auto h = m_session.touchManager->begin(key, pos);

            QTimer::singleShot(delay, m_session.receiver, [this, node, h, pos]() {
                if (!m_session.touchManager->isActive(h)) {
                    return;
                }
                m_mouseLook.takeOverTouch(h, pos);
                QPointF speedRatio = node.data.rotaryTable.speedRatio;
                m_mouseLook.setTemporarySpeedRatio(speedRatio);
            });
        } else {
            const auto h = m_session.touchManager->handleForKey(key);
            if (!h.valid()) {
                return;
            }
            const QPointF fallbackPos = m_session.touchSlots->value(key);
            const QPointF touchUpPos = m_mouseLook.releaseTakeOverTouch(h, fallbackPos);
            m_session.touchSlots->remove(key);
            m_session.touchManager->end(h, touchUpPos);
        }
    }
}

void KeyGesture::processAndroidKey(AndroidKeycode androidKey, QEvent::Type type)
{
    if (AKEYCODE_UNKNOWN == androidKey) {
        return;
    }
    AndroidKeyeventAction action;
    switch (type) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::KeyPress:
        action = AKEY_EVENT_ACTION_DOWN;
        break;
    case QEvent::MouseButtonRelease:
    case QEvent::KeyRelease:
        action = AKEY_EVENT_ACTION_UP;
        break;
    default:
        return;
    }
    if (m_sendKey) {
        m_sendKey(action, androidKey);
    }
}
