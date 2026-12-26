#include "steerwheelcontroller.h"

#include <QDebug>
#include <QKeyEvent>
#include <QRandomGenerator>

#include "inputconvertgame_utils.h"
#include "gameloop.h"
#include "touchslots.h"

// loop tick interval used for delay queue timing (milliseconds)
static const int LOOP_INTERVAL_MS = 8;
static const int MAX_HISTORY = 3; // 保留最近3个点

SteerWheelController::SteerWheelController(GameInputSession &session, GameInputContext &context)
    : m_session(session), m_context(context)
{
}

void SteerWheelController::setStopMobaWheelTimerCallback(std::function<void()> callback)
{
    m_onStopMobaWheelTimer = std::move(callback);
}

void SteerWheelController::processSteerWheel(const KeyMap::KeyMapNode &node, const QKeyEvent *from)
{
    TouchManager *touchManager = m_session.touchManager;
    TouchSlots *touchSlots = m_session.touchSlots;
    SteerWheelState &steerWheel = steer();

    // 方向盘按键会更新 pressedNum / 延迟队列，按需唤醒 8ms 循环
    if (m_session.loop) {
        m_session.loop->ensureRunning();
    }
    const int key = from->key();
    // 是否按下
    const bool keyPress = from->type() == QEvent::KeyPress;
    const bool boostKey = key == node.data.steerWheel.boost.key;

    if (key == node.data.steerWheel.switchKey.key) {
        if (!keyPress)
            return;
        steerWheel.clickMode = !steerWheel.clickMode;
        return;
    }
    if (key == node.data.steerWheel.fixedKey.key) {
        if (!keyPress)
            return;
        steerWheel.fixedStick = !steerWheel.fixedStick;
        qDebug() << "steer wheel fixed stick:" << steerWheel.fixedStick;
        return;
    }

    // identify keys
    const bool toggleMode = steerWheel.mobaWheel.toggleMode;
    const bool isDirectionKey = key == node.data.steerWheel.up.key || key == node.data.steerWheel.right.key
                                || key == node.data.steerWheel.down.key || key == node.data.steerWheel.left.key;
    // toggleMode 下只通过鼠标映射控制移动，禁用 WASD 等方向键方向盘（按下/松开均忽略）
    if (toggleMode && isDirectionKey) {
        return;
    }
    if (key == node.data.steerWheel.up.key) {
        steerWheel.pressedUp = keyPress;
        steerWheel.clickPos = node.data.steerWheel.up.pos;
    } else if (key == node.data.steerWheel.right.key) {
        steerWheel.pressedRight = keyPress;
        steerWheel.clickPos = node.data.steerWheel.right.pos;
    } else if (key == node.data.steerWheel.down.key) {
        steerWheel.pressedDown = keyPress;
        steerWheel.clickPos = node.data.steerWheel.down.pos;
    } else if (key == node.data.steerWheel.left.key) { // left
        steerWheel.pressedLeft = keyPress;
        steerWheel.clickPos = node.data.steerWheel.left.pos;
    }
    if (steerWheel.clickMode) {
        if (QEvent::KeyPress == from->type()) {
            const QPointF clickPos = generatePos(steerWheel.clickPos, 0.01, 3);
            touchSlots->record(from->key(), clickPos);
            const auto h = touchManager->begin(from->key(), clickPos);
            Q_UNUSED(h);
        } else if (QEvent::KeyRelease == from->type()) {
            touchManager->end(touchManager->handleForKey(from->key()), touchSlots->value(from->key()));
        }
        return;
    }
    // calc offset and wheelPressed number
    QPointF offset(0.0, 0.0);
    int pressedNum = 0;
    if (steerWheel.pressedUp) {
        ++pressedNum;
        offset.ry() -= node.data.steerWheel.up.extendOffset;
        steerWheel.delayData.offsetY = { 0, offset.y() };
    }
    if (steerWheel.pressedRight) {
        ++pressedNum;
        offset.rx() += node.data.steerWheel.right.extendOffset;
    }
    if (steerWheel.pressedDown) {
        ++pressedNum;
        offset.ry() += node.data.steerWheel.down.extendOffset;
        steerWheel.delayData.offsetY = { 0, offset.y() };
    }
    if (steerWheel.pressedLeft) {
        ++pressedNum;
        offset.rx() -= node.data.steerWheel.left.extendOffset;
    }
    steerWheel.delayData.pressedNum = pressedNum;

    if (boostKey) {
        if (!keyPress)
            return;
        if (!steerWheel.pressedUp) {
            steerWheel.pressedBoost = true;
            return;
        }
        steerWheel.pressedBoost = !steerWheel.pressedBoost;
    } else if (key == node.data.steerWheel.up.key) {
        if (keyPress) {
            if (from->modifiers() & Qt::ShiftModifier && node.data.steerWheel.boost.key == Qt::Key_Shift) {
                steerWheel.pressedBoost = true; // 按下shift键持续奔跑
            }
            if (from->modifiers() & Qt::ControlModifier && node.data.steerWheel.boost.key == Qt::Key_Control) {
                steerWheel.pressedBoost = true; // 按下Ctrl键持续奔跑
            }
            if (from->modifiers() & Qt::AltModifier && node.data.steerWheel.boost.key == Qt::Key_Alt) {
                steerWheel.pressedBoost = true; // 按下Alt键持续奔跑
            }
        } else if (pressedNum > 0) {
            steerWheel.pressedBoost = false; // 取消持续奔跑
        }
    }

    if (steerWheel.pressedBoost) {
        if (steerWheel.pressedUp) {
            offset.ry() -= node.data.steerWheel.boost.extendOffset;
            steerWheel.delayData.offsetY = { 0, offset.y() };
        }
        if (steerWheel.pressedRight) {
            offset.rx() += node.data.steerWheel.boost.extendOffset;
        }
        if (steerWheel.pressedLeft) {
            offset.rx() -= node.data.steerWheel.boost.extendOffset;
        }
        if (steerWheel.pressedDown) {
            offset.ry() += node.data.steerWheel.boost.extendOffset;
            steerWheel.delayData.offsetY = { 0, offset.y() };
        }
    }

    if (pressedNum > 1) {
        offset /= generateDouble(1.5, 2);
    }

    int frame = 3;
    if (steerWheel.simulateWheel) {
        frame = 15;
    }
    steerWheel.delayData.queueTimer.clear();
    steerWheel.delayData.queuePos.clear();
    // last key release and timer no active, active timer to detouch
    if (pressedNum == 0) {
        if (toggleMode) {
            return;
        }

        if (steerWheel.mobaWheel.mouseWheeling)
            return;

        if (steerWheel.mobaWheel.buttonPressed) {
            steerWheel.mobaWheel.mouseWheeling = true;
            m_context.setMobaMouseMovePending(true);
            return;
        }
        //取消持续奔跑
        steerWheel.pressedBoost = false;

        const double distance = calcDistance(steerWheel.delayData.currentPos, steerWheel.centerPos);
        if (steerWheel.simulateWheel && distance >= node.data.steerWheel.up.extendOffset) {
            updatePosition(steerWheel.centerPos);
            steerWheel.delayData.path = generateBezierPath(steerWheel.delayData.historyPoints);
            GameInputContext::getDelayQueue(steerWheel.delayData.queuePos, steerWheel.delayData.queueTimer, false, 8, 0, frame, steerWheel.delayData.path);
            return;
        }

        if (!steerWheel.wheeling) {
            return;
        }
        touchManager->end(touchManager->handleForKey(steerWheel.touchKey), steerWheel.delayData.currentPos);
        steerWheel.wheeling = false;
        return;
    }

    if (pressedNum > 0) {
        steerWheel.mobaWheel.mouseWheeling = false;
    }

    // 只有一个按键按下，且没有正在操作方向盘
    // 如果是boost按键，则不处理
    // 如果是第一个按键，则开始操作方向盘
    if (pressedNum == 1 && keyPress && !boostKey && !steerWheel.wheeling) {
        if (steerWheel.wheeling) {
            return;
        }

        if (steerWheel.mobaWheel.mouseWheeling) {
            if (m_onStopMobaWheelTimer) {
                m_onStopMobaWheelTimer();
            }
        }

        QPointF centerPos = node.data.steerWheel.centerPos;
        if (steerWheel.simulateWheel && !steerWheel.fixedStick) {
            centerPos = generatePos(node.data.steerWheel.centerPos, 0.025, 3);
        }
        const auto h = touchManager->begin(steerWheel.touchKey, centerPos);
        if (!h.valid()) {
            return;
        }
        steerWheel.wheeling = true;
        steerWheel.centerPos = centerPos;

        QPointF endPos = centerPos + offset;

        if (steerWheel.simulateWheel) {
            double distance = calcDistance(centerPos, endPos);
            endPos = generatePos(endPos, distance * 0.05, 2);
        }

        steerWheel.delayData.historyPoints.clear();
        steerWheel.delayData.historyPoints.append(centerPos);
        updatePosition(endPos);

        steerWheel.delayData.currentPos = centerPos;
        steerWheel.delayData.path = generateBezierPath(steerWheel.delayData.historyPoints);
        GameInputContext::getDelayQueue(steerWheel.delayData.queuePos, steerWheel.delayData.queueTimer, false, 8, 0, frame, steerWheel.delayData.path);
    } else {
        bool slowEnd = true;
        if (boostKey) {
            slowEnd = false; // boost 按键不需要慢速结束
        }
        const QPointF startPos = steerWheel.delayData.currentPos;
        const QPointF centerPos = steerWheel.centerPos;
        const QPointF endPos = centerPos + offset;

        if (pressedNum > 1) {
            steerWheel.delayData.isEnd = true;
            slowEnd = false;
        }
        if (!steerWheel.simulateWheel) {
            slowEnd = false;
        }
        updatePosition(endPos);
        steerWheel.delayData.endPos = endPos;
        steerWheel.delayData.shakeEndPos = endPos;

        if (!steerWheel.wheeling)
            return;

        steerWheel.delayData.path = generateLinePath(startPos, endPos);
        GameInputContext::getDelayQueue(steerWheel.delayData.queuePos, steerWheel.delayData.queueTimer, slowEnd, 8, 0, frame, steerWheel.delayData.path);
    }
}

void SteerWheelController::tick()
{
    onWheelTimer(steer().touchKey);
}

bool SteerWheelController::hasPendingWork() const
{
    const SteerWheelState &sw = m_context.steerWheel();
    const bool wheelLoopSuppressed = sw.mobaWheel.toggleMode && sw.mobaWheel.mouseMapping;
    if (!wheelLoopSuppressed) {
        const auto &delayData = sw.delayData;
        if (!delayData.queuePos.isEmpty()) {
            return true;
        }
        if (delayData.pressedNum > 1 && sw.simulateWheel) {
            return true;
        }
        if (delayData.pressedNum == 0 && !sw.mobaWheel.toggleMode && sw.wheeling && !sw.keepMove && !sw.mobaWheel.mouseWheeling) {
            return true;
        }
    }
    return false;
}

void SteerWheelController::cancel()
{
    SteerWheelState &sw = steer();
    if (sw.mobaWheel.toggleMode) {
        return;
    }
    if (sw.wheeling) {
        const auto h = m_session.touchManager->handleForKey(sw.touchKey);
        if (h.valid()) {
            m_session.touchManager->end(h, sw.delayData.currentPos);
        }
        sw.wheeling = false;
    }
    if (sw.mobaWheel.mouseWheeling) {
        const auto h = m_session.touchManager->handleForKey(sw.touchKey);
        if (h.valid()) {
            m_session.touchManager->end(h, sw.delayData.currentPos);
        }
        sw.mobaWheel.mouseWheeling = false;
        sw.mobaWheel.buttonPressed = false;
    }
}

void SteerWheelController::onWheelTimer(const int key)
{
    SteerWheelState &steerWheel = steer();
    if (steerWheel.mobaWheel.toggleMode && steerWheel.mobaWheel.mouseMapping) {
        return;
    }
    const auto h = m_session.touchManager->handleForKey(key);
    if (!steerWheel.delayData.queuePos.empty()) {
        // accumulate elapsed milliseconds and only dequeue when accumulated
        // milliseconds reach the head timer value
        steerWheel.delayData.msAccum += LOOP_INTERVAL_MS;
        const quint32 headMs = steerWheel.delayData.queueTimer.head();
        if (steerWheel.delayData.msAccum < headMs) {
            return;
        }
        // consume the head timer and dequeue one position
        steerWheel.delayData.msAccum = 0;
        steerWheel.delayData.currentPos = steerWheel.delayData.queuePos.dequeue();
        steerWheel.delayData.queueTimer.dequeue();
        m_session.touchManager->move(h, steerWheel.delayData.currentPos);
    } else {
        // reset accumulator when queue is empty
        steerWheel.delayData.msAccum = 0;
        if (steerWheel.delayData.pressedNum == 0) {
            if (steerWheel.mobaWheel.toggleMode) {
                return;
            }
            if (!steerWheel.wheeling || steerWheel.keepMove) {
                return;
            }
            if (steerWheel.mobaWheel.mouseWheeling) {
                return;
            }
            m_session.touchManager->end(h, steerWheel.delayData.currentPos);
            steerWheel.wheeling = false;
            return;
        }
        if (steerWheel.delayData.pressedNum > 1 && steerWheel.simulateWheel) {
            // 如果有两个按键按下，则计算中间点
            QPointF startPos = steerWheel.delayData.shakeEndPos;
            QPointF endPos = steerWheel.delayData.middlePoint;
            if (steerWheel.delayData.isEnd) {
                QPointF middlePoint = pointAtPercent(steerWheel.centerPos + steerWheel.delayData.offsetY, steerWheel.delayData.endPos, 0.5);
                middlePoint = generatePos(middlePoint, 0.01, 2);
                endPos = middlePoint;
                steerWheel.delayData.middlePoint = middlePoint;
            } else {
                const double distance = calcDistance(steerWheel.centerPos, startPos);
                const double radius = distance * 0.1;
                startPos = generatePos(steerWheel.delayData.endPos, radius, 2);
                steerWheel.delayData.shakeEndPos = startPos;
                std::swap(startPos, endPos);
            }
            steerWheel.delayData.path = generateLinePath(startPos, endPos);
            GameInputContext::getDelayQueue(
                steerWheel.delayData.queuePos, steerWheel.delayData.queueTimer, false, 16, 16, 15, steerWheel.delayData.path);
            steerWheel.delayData.isEnd = !steerWheel.delayData.isEnd;
        }
    }
}

void SteerWheelController::updatePosition(const QPointF &newPos)
{
    SteerWheelState &steerWheel = steer();
    steerWheel.delayData.historyPoints.append(newPos);
    if (steerWheel.delayData.historyPoints.size() > MAX_HISTORY) {
        steerWheel.delayData.historyPoints.removeFirst(); // 移除最旧的点
    }
}
