#include "custommousegesture.h"

#include <QDebug>
#include <QMouseEvent>
#include <QRandomGenerator>
#include <QTimer>

#include "inputconvertgame_utils.h"
#include "gameloop.h"
#include "keygesture.h"
#include "mouselookcontroller.h"
#include "pointercontroller.h"
#include "touchslots.h"

CustomMouseGesture::CustomMouseGesture(GameInputSession &session,
                                       PointerController &pointer,
                                       KeyGesture &keys,
                                       MouseLookController &mouseLook)
    : m_session(session), m_pointer(pointer), m_keys(keys), m_mouseLook(mouseLook)
{
}

bool CustomMouseGesture::processMouseClick(const QMouseEvent *from)
{
    const KeyMap::KeyMapNode *node = m_session.keyMap->nodeForMouseButton(from->button());
    if (!node) {
        return false;
    }
    KeyMap::KeyMapType type = node->type;
    if (type == KeyMap::KMT_DUAL_MODE) {
        if (!m_pointer.pointerMode()) {
            type = node->data.dualMode.accurateType;
        } else {
            type = node->data.dualMode.mouseType;
        }
        if (type == KeyMap::KMT_INVALID) {
            return false;
        }
    }
    switch (type) {
    case KeyMap::KMT_CLICK: {
        if (m_pointer.pointerMode()) {
            return false;
        }
        processBoundMouseClick(from, *node);
        return true;
    }
    case KeyMap::KMT_ANDROID_KEY: {
        m_keys.processAndroidKey(node->data.androidKey.keyNode.androidKey, from->type());
        return true;
    }
    case KeyMap::KMT_CLICK_MULTI: {
        if (QEvent::MouseButtonPress != from->type()) {
            return true;
        }
        int button = from->button();
        int delay = 0;
        const KeyMap::DelayClickNode *nodes = node->data.clickMulti.keyNode.delayClickNodes;
        const int count = node->data.clickMulti.keyNode.delayClickNodesCount;
        for (int i = 0; i < count; i++) {
            delay += QRandomGenerator::global()->bounded(nodes[i].delay, nodes[i].delay + 10);
            delay += nodes[i].delay;
            const int downDelay = delay;
            QPointF clickPos = generatePos(nodes[i].pos, 0.02);

            // Don't up it too fast
            delay += QRandomGenerator::global()->bounded(20, 30);
            const int upDelay = delay;
            const quint64 epoch = m_session.loop->epoch();

            QTimer::singleShot(downDelay, m_session.receiver, [this, button, clickPos, downDelay, upDelay, epoch]() {
                if (epoch != m_session.loop->epoch()) {
                    return;
                }
                const auto h = m_session.touchManager->begin(button, clickPos);
                QTimer::singleShot(upDelay - downDelay, m_session.receiver, [this, h, clickPos]() {
                    m_session.touchManager->end(h, clickPos);
                });
            });
        }
        return true;
    }
    case KeyMap::KMT_MOBA_WHEEL: {
        return mobaWheelHandler ? mobaWheelHandler(from) : false;
    }
    default:
        return false;
    }
}

void CustomMouseGesture::processBoundMouseClick(const QMouseEvent *from, const KeyMap::KeyMapNode &node)
{
    if (QEvent::MouseButtonPress == from->type() || QEvent::MouseButtonDblClick == from->type()) {
        QPointF pos = generatePos(node.data.click.keyNode.pos, node.data.click.keyNode.radius);
        m_session.touchSlots->record(from->button(), pos);
        const auto h = m_session.touchManager->begin(from->button(), pos);
        Q_UNUSED(h);
    }
    if (QEvent::MouseButtonRelease == from->type()) {
        m_session.touchManager->end(m_session.touchManager->handleForKey(from->button()), m_session.touchSlots->value(from->button()));
        if (node.freshMouseMove) {
            m_mouseLook.stopLookMove();
        }
    }
}

bool CustomMouseGesture::processCustomMouseClick(const QMouseEvent *from)
{
    TouchManager *touchManager = m_session.touchManager;
    TouchSlots *touchSlots = m_session.touchSlots;
    const QSize showSize = *m_session.showSize;

    if (QEvent::MouseButtonPress == from->type() || QEvent::MouseButtonDblClick == from->type()) {
        if (from->button() == Qt::LeftButton) {
            if (from->modifiers() & Qt::ControlModifier && !m_session.keyMap->mobaWheel()) {
                QPointF pos = from->localPos();
                int key = Qt::ControlModifier + Qt::LeftButton;
                // convert pos
                pos.setX(pos.x() / showSize.width());
                pos.setY(pos.y() / showSize.height());
                int delay = 0;
                int clickTime = 2;
                for (int i = 0; i < clickTime; i++) {
                    const int downDelay = delay;
                    QPointF clickPos = generatePos(pos, 0.005);
                    // Don't up it too fast
                    delay += QRandomGenerator::global()->bounded(10, 20);
                    if (i >= clickTime - 1) {
                        delay = delay * 2;
                    }
                    const int upDelay = delay;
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
                    delay += QRandomGenerator::global()->bounded(10, 20);
                }
                return true;
            }
            // pos
            QPointF pos = from->localPos();
            // convert pos
            pos.setX(pos.x() / showSize.width());
            pos.setY(pos.y() / showSize.height());
            touchSlots->record(from->button(), pos);
            const auto h = touchManager->begin(from->button(), pos);
            Q_UNUSED(h);
            qDebug() << "left button click ";
            return true;
        }
        if (from->button() == Qt::RightButton) {
            if (from->modifiers() & Qt::ControlModifier && !m_session.keyMap->mobaWheel()) {
                m_keys.dragStop();
                // pos
                QPointF pos = from->localPos();
                // convert pos
                pos.setX(pos.x() / showSize.width());
                pos.setY(pos.y() / showSize.height());
                // 执行自定义操作（如多选、缩放等）
                // stop last
                if (m_keys.dragTimerActive()) {
                    return false;
                }
                // start this
                const auto h = touchManager->begin(Qt::Key_Control + Qt::RightButton, pos);
                if (!h.valid()) {
                    return true;
                }

                QPointF endPos(0, pos.y());
                if (pos.x() <= 0.5) {
                    endPos.setX(0.01);
                    if (pos.y() >= 0.7) {
                        endPos.setY(QRandomGenerator::global()->generateDouble() * 0.1 + 0.6);
                    }
                } else {
                    endPos.setX(0.99);
                }
                m_keys.startCustomDrag(Qt::Key_Control + Qt::RightButton, pos, endPos, 25);
                return true;
            }
            qDebug() << "right button click";
            m_keys.processAndroidKey(AKEYCODE_BACK, QEvent::KeyPress);
            const int delay = QRandomGenerator::global()->bounded(30, 50);
            QTimer::singleShot(delay, m_session.receiver, [this]() {
                m_keys.processAndroidKey(AKEYCODE_BACK, QEvent::KeyRelease);
            });
        }
    }
    if (QEvent::MouseMove == from->type()) {
        if (!(from->buttons() & Qt::LeftButton)) {
            return false;
        }
        const auto h = touchManager->handleForKey(Qt::LeftButton);
        // pos
        QPointF pos = from->localPos();
        // convert pos
        pos.setX(pos.x() / showSize.width());
        pos.setY(pos.y() / showSize.height());
        touchSlots->record(Qt::LeftButton, pos);
        touchManager->move(h, touchSlots->value(Qt::LeftButton));
        return true;
    }
    if (QEvent::MouseButtonRelease == from->type()) {
        if (from->button() == Qt::LeftButton) {
            if (from->modifiers() & Qt::ControlModifier && !m_session.keyMap->mobaWheel()) {
                return true;
            }
            const auto h = touchManager->handleForKey(from->button());
            touchManager->end(h, touchSlots->value(from->button()));
        }
        return true;
    }
    return true;
}
