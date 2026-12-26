#include "wheelgesture.h"

#include <QDebug>
#include <QRandomGenerator>
#include <QWheelEvent>

#include "inputconvertgame_utils.h"
#include "touchslots.h"

WheelGesture::WheelGesture(GameInputSession &session)
    : m_session(session)
{
    m_scrollTimer.setSingleShot(true);
    QObject::connect(&m_scrollTimer, &QTimer::timeout, &m_scrollTimer, [this]() { onWheelScrollTimer(); });

    m_upTimer.setSingleShot(true);
    QObject::connect(&m_upTimer, &QTimer::timeout, &m_upTimer, [this]() { onWheelUpTimer(); });
}

WheelGesture::~WheelGesture()
{
    cancel();
}

void WheelGesture::handleWheel(const QWheelEvent *from, bool pointerMode)
{
    TouchManager *touchManager = m_session.touchManager;
    TouchSlots *touchSlots = m_session.touchSlots;

    if (!pointerMode) {
        if (m_wheelDelayData.wheeling) {
            return;
        }
        m_wheelDelayData.wheeling = true;

        QPointF processedPos = generatePos(QPointF{ 0.96, 0.28 }, 0.01, 3);
        touchSlots->record(QEvent::Wheel, processedPos);

        const auto h = touchManager->begin(QEvent::Wheel, processedPos);

        int delay = 0;
        int wheelDelay = 0;
        if (from->angleDelta().y() > 0) {
            qDebug() << "wheel up";
            delay = QRandomGenerator::global()->bounded(30, 50);
            wheelDelay = 500;
        } else {
            qDebug() << "wheel down";
            delay = QRandomGenerator::global()->bounded(300, 450);
            wheelDelay = 500;
        }
        QTimer::singleShot(delay, m_session.receiver, [this, h]() {
            m_session.touchManager->end(h, m_session.touchSlots->value(QEvent::Wheel));
        });
        QTimer::singleShot(wheelDelay, m_session.receiver, [this]() { m_wheelDelayData.wheeling = false; });
    } else {
        if (m_wheelDelayData.wheeling) {
            return;
        }
        m_wheelDelayData.wheeling = true;
        const QSize showSize = *m_session.showSize;
        QPointF pos = from->position();
        QPointF startPos = QPointF(pos.x() / showSize.width(), pos.y() / showSize.width());

        if (from->modifiers() & Qt::AltModifier) {

            QPointF leftStartPos = { qBound(0.001, startPos.x() - 0.01, 0.99), startPos.y() };
            QPointF rightStartPos = { qBound(0.001, startPos.x() + 0.01, 0.99), startPos.y() };
            QPointF leftEndPos = { qBound(0.0025, leftStartPos.x() - 0.025, 0.99), leftStartPos.y() };
            QPointF rightEndPos = { qBound(0.0025, rightStartPos.x() + 0.025, 0.99), rightStartPos.y() };

            if (from->angleDelta().x() > 0) {
                //上滚放大，由中心向外移动
                qDebug() << "wheel up" << leftStartPos << rightStartPos << leftEndPos << rightEndPos;
            } else {
                //下滚缩小，由外向中心移动
                std::swap(leftStartPos, leftEndPos);
                std::swap(rightStartPos, rightEndPos);
                qDebug() << "wheel down" << leftStartPos << rightStartPos << leftEndPos << rightEndPos;
            }

            QQueue<QPointF> leftQueuePos;
            QQueue<QPointF> rightQueuePos;
            QQueue<quint32> queueTimer;

            const int leftKey = Qt::AltModifier + Qt::Key_Zoom + Qt::Key_Left;
            const int rightKey = Qt::AltModifier + Qt::Key_Zoom + Qt::Key_Right;

            generateCurvedDelayQueue(leftStartPos, leftEndPos, 30, leftQueuePos, queueTimer);
            m_wheelDelayData.dragData.append({ leftKey, leftStartPos, leftStartPos, leftQueuePos });

            generateCurvedDelayQueue(rightStartPos, rightEndPos, 30, rightQueuePos, queueTimer);
            m_wheelDelayData.dragData.append({ rightKey, rightStartPos, rightStartPos, rightQueuePos });

            // 双指缩放：左右两个触点各自持有句柄
            const auto hLeft = touchManager->begin(leftKey, leftStartPos);
            Q_UNUSED(hLeft);
            const auto hRight = touchManager->begin(rightKey, rightStartPos);
            Q_UNUSED(hRight);

            m_wheelDelayData.stepTime = 8;
            m_wheelDelayData.wheelDelayUpTime = 200;
        } else {
            startPos.setY(0.5);
            QPointF endPos = startPos;
            if (from->angleDelta().y() > 0) {
                endPos.setY(startPos.y() + generateDouble(0.49, 0.5));
                qDebug() << "wheel up" << endPos;
            } else {
                endPos.setY(startPos.y() - generateDouble(0.49, 0.5));
                qDebug() << "wheel down" << endPos;
            }

            QQueue<QPointF> QueuePos;
            QQueue<quint32> queueTimer;
            generateCurvedDelayQueue(startPos, endPos, 30, QueuePos, queueTimer);

            m_wheelDelayData.dragData.append({ QEvent::Wheel, startPos, startPos, QueuePos });

            const auto h = touchManager->begin(QEvent::Wheel, startPos);
            Q_UNUSED(h);

            m_wheelDelayData.stepTime = 8;
            m_wheelDelayData.wheelDelayUpTime = 150;
        }
        m_scrollTimer.start(8);
    }
}

void WheelGesture::onWheelScrollTimer()
{
    bool hasDrag = false;
    for (auto &item : m_wheelDelayData.dragData) {
        if (item.queuePos.empty()) {
            continue;
        }
        const auto h = m_session.touchManager->handleForKey(item.pressKey);
        item.currentPos = item.queuePos.dequeue();
        m_session.touchManager->move(h, item.currentPos);
        if (!item.queuePos.empty()) {
            hasDrag = true;
        }
    }

    if (hasDrag) {
        m_scrollTimer.start(m_wheelDelayData.stepTime);
        return;
    }
    m_upTimer.stop();
    m_upTimer.start(m_wheelDelayData.wheelDelayUpTime);
}

void WheelGesture::onWheelUpTimer()
{
    for (auto &item : m_wheelDelayData.dragData) {
        const auto h = m_session.touchManager->handleForKey(item.pressKey);
        m_session.touchManager->end(h, item.currentPos);
        qDebug() << "WheelUp id:" << h.id;
    }

    m_wheelDelayData.dragData.clear();
    m_wheelDelayData.wheeling = false;
}

void WheelGesture::cancel()
{
    m_scrollTimer.stop();
    m_upTimer.stop();
    for (auto &item : m_wheelDelayData.dragData) {
        const auto h = m_session.touchManager->handleForKey(item.pressKey);
        if (h.valid()) {
            m_session.touchManager->end(h, item.currentPos);
        }
    }
    m_wheelDelayData.dragData.clear();
    m_wheelDelayData.wheeling = false;
}
