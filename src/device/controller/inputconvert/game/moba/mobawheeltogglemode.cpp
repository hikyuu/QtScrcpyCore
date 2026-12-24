#include "mobawheeltogglemode.h"
#include "game/gameinputcontext.h"

#include <QDebug>
#include <QKeyEvent>
#include <QMouseEvent>

MobaWheelToggleMode::MobaWheelToggleMode(GameInputContext &context) : m_context(context)
{
}

MobaWheelToggleMode::~MobaWheelToggleMode() = default;

void MobaWheelToggleMode::clearDelayQueue()
{
    auto &delayData = m_context.steerWheel().delayData;
    delayData.queuePos.clear();
    delayData.queueTimer.clear();
    delayData.msAccum = 0;
}

bool MobaWheelToggleMode::onMouseWheel(const QMouseEvent *from)
{
    if (QEvent::MouseButtonRelease == from->type()) {
        // Toggle mode ignores mouse release completely.
        return true;
    }
    if (QEvent::MouseButtonPress != from->type() && QEvent::MouseButtonDblClick != from->type()) {
        return true;
    }

    const KeyMap::MobaWheelSettings *mobaWheel = m_context.keyMap().mobaWheel();
    if (!mobaWheel) {
        return true;
    }
    const KeyMap::KeyNode &releaseKey = mobaWheel->releaseKey;
    if (releaseKey.type == KeyMap::AT_MOUSE && releaseKey.key == from->button()) {
        releaseImmediately();
        return true;
    }

    const KeyMap::KeyNode &keyNode = mobaWheel->keyNode;
    if (keyNode.type == KeyMap::AT_MOUSE && keyNode.key == from->button()) {
        activatePointerMapping(from->localPos(), from->button());
        return true;
    }

    const KeyMap::KeyNode &latchKey = mobaWheel->latchKey;
    if (latchKey.type == KeyMap::AT_MOUSE && latchKey.key == from->button()) {
        toggleDirectionLatch();
        return true;
    }
    return true;
}

void MobaWheelToggleMode::activatePointerMapping(const QPointF &localPos, int touchKey)
{
    auto &steerWheel = m_context.steerWheel();
    auto &mobaWheel = steerWheel.mobaWheel;

    mobaWheel.localPos = localPos;

    // 轮盘已按下时先重置轮盘，再重新按下
    if (steerWheel.wheeling) {
        releaseImmediately();
    }

    clearDelayQueue();
    steerWheel.touchKey = touchKey;
    steerWheel.centerPos = mobaWheel.wheelCenterPos;
    steerWheel.delayData.currentPos = mobaWheel.wheelCenterPos;
    steerWheel.delayData.pressedNum = 0;
    steerWheel.delayData.historyPoints.clear();

    const auto h = m_context.touchManager()->begin(steerWheel.touchKey, mobaWheel.wheelCenterPos);
    if (!h.valid()) {
        return;
    }
    qDebug() << "moba wheel toggle down id:" << h.id << " pos:" << mobaWheel.wheelCenterPos;

    steerWheel.wheeling = true;
    steerWheel.mobaWheel.mouseWheeling = false;
    steerWheel.mobaWheel.buttonPressed = false;

    // 每次点击轮盘键：确保轮盘已激活，开启鼠标映射并按当前鼠标方位立即发送移动
    m_directionLatched = false;
    m_keyLatchAcquired = false;
    steerWheel.mobaWheel.mouseMapping = true;
    m_context.setMobaMouseMovePending(true);
    m_context.ensureLoopTimerRunning();
    onMouseMoveInternal();
}

bool MobaWheelToggleMode::onMouseMove(const QMouseEvent *from)
{
    auto &steerWheel = m_context.steerWheel();
    auto &mobaWheel = steerWheel.mobaWheel;

    mobaWheel.localPos = from->localPos();
    if (steerWheel.wheeling && mobaWheel.mouseMapping && !m_directionLatched) {
        m_context.setMobaMouseMovePending(true);
        m_context.ensureLoopTimerRunning();
    }
    return true;
}

void MobaWheelToggleMode::onMouseMoveInternal()
{
    auto &steerWheel = m_context.steerWheel();
    auto &mobaWheel = steerWheel.mobaWheel;

    if (!steerWheel.wheeling || !mobaWheel.mouseMapping || m_directionLatched) {
        return;
    }

    applyMappedDirection();
}

void MobaWheelToggleMode::applyMappedDirection()
{
    auto &steerWheel = m_context.steerWheel();
    auto &mobaWheel = steerWheel.mobaWheel;

    const double speedRatio = mobaWheel.speedRatio;
    const QPointF rawPos{ mobaWheel.localPos.x() / m_context.showSize().width(),
                          mobaWheel.localPos.y() / m_context.showSize().height() };
    const QPointF distance = GameInputContext::calcPerspectiveSkillDistance(rawPos, mobaWheel.characterCenterPos, speedRatio);
    const QPointF endPos{ mobaWheel.wheelCenterPos + distance };

    mobaWheel.endPos = endPos;

    clearDelayQueue();
    steerWheel.delayData.currentPos = endPos;
    m_context.touchManager()->move(m_context.touchManager()->handleForKey(steerWheel.touchKey), endPos);
}

void MobaWheelToggleMode::toggleDirectionLatch()
{
    auto &steerWheel = m_context.steerWheel();
    auto &mobaWheel = steerWheel.mobaWheel;

    if (!steerWheel.wheeling || !mobaWheel.mouseMapping) {
        return;
    }

    if (!m_directionLatched) {
        // 锁存前先把当前指针方位落到轮盘，之后鼠标移动不再改变方向
        applyMappedDirection();
        m_directionLatched = true;
        m_context.setMobaMouseMovePending(false);
        qDebug() << "moba wheel direction latched, pos:" << mobaWheel.endPos;
    } else {
        // 再次按下锁存键：保持锁存状态，用当前指针方位刷新锁存映射点
        applyMappedDirection();
        m_context.setMobaMouseMovePending(false);
        qDebug() << "moba wheel direction latch updated, pos:" << mobaWheel.endPos;
    }
}

bool MobaWheelToggleMode::setKeyLatch(LatchSource source, bool pressed)
{
    auto &steerWheel = m_context.steerWheel();
    auto &mobaWheel = steerWheel.mobaWheel;
    bool &held = (source == LatchSource::Modifier) ? m_modifierLatchHeld : m_directionKeyLatchHeld;

    if (pressed) {
        if (!steerWheel.wheeling || !mobaWheel.mouseMapping) {
            return false;
        }
        if (!held) {
            held = true;
            if (!m_directionLatched) {
                // 锁存前先按当前指针方位落一次轮盘，按住期间鼠标移动不再改变方向
                applyMappedDirection();
                m_directionLatched = true;
                m_keyLatchAcquired = true;
                m_context.setMobaMouseMovePending(false);
                qDebug() << "moba wheel direction latched by key, pos:" << mobaWheel.endPos;
            }
        }
        return true;
    }

    if (!held) {
        return false;
    }
    held = false;
    if (m_keyLatchAcquired && !m_modifierLatchHeld && !m_directionKeyLatchHeld) {
        m_keyLatchAcquired = false;
        m_directionLatched = false;
        // 全部松开后立即按当前指针方位恢复轮盘方向
        onMouseMoveInternal();
        m_context.setMobaMouseMovePending(false);
        qDebug() << "moba wheel direction unlatched by key, pos:" << mobaWheel.endPos;
    }
    return true;
}

bool MobaWheelToggleMode::onKeyEvent(const QKeyEvent *from)
{
    const KeyMap::MobaWheelSettings *mobaWheel = m_context.keyMap().mobaWheel();
    if (!mobaWheel) {
        return false;
    }
    const KeyMap::KeyNode &releaseKey = mobaWheel->releaseKey;
    if (releaseKey.type == KeyMap::AT_KEY && releaseKey.key == from->key()) {
        if (QEvent::KeyPress == from->type()) {
            releaseImmediately();
        }
        return true;
    }
    const KeyMap::KeyNode &keyNode = mobaWheel->keyNode;
    if (keyNode.type == KeyMap::AT_KEY && keyNode.key == from->key()) {
        if (QEvent::KeyPress == from->type()) {
            activatePointerMapping(m_context.steerWheel().mobaWheel.localPos, from->key());
        }
        return true;
    }
    const KeyMap::KeyNode &latchKey = mobaWheel->latchKey;
    if (latchKey.type == KeyMap::AT_KEY && latchKey.key == from->key()) {
        if (QEvent::KeyPress == from->type()) {
            toggleDirectionLatch();
        }
        return true;
    }
    return false;
}

void MobaWheelToggleMode::releaseImmediately()
{
    auto &steerWheel = m_context.steerWheel();
    auto &mobaWheel = steerWheel.mobaWheel;

    clearDelayQueue();
    steerWheel.delayData.pressedNum = 0;
    steerWheel.pressedUp = false;
    steerWheel.pressedDown = false;
    steerWheel.pressedLeft = false;
    steerWheel.pressedRight = false;
    steerWheel.pressedBoost = false;
    mobaWheel.mouseMapping = false;
    mobaWheel.mouseWheeling = false;
    mobaWheel.buttonPressed = false;
    m_directionLatched = false;
    m_modifierLatchHeld = false;
    m_directionKeyLatchHeld = false;
    m_keyLatchAcquired = false;
    m_context.setMobaMouseMovePending(false);

    if (!steerWheel.wheeling) {
        return;
    }

    const auto h = m_context.touchManager()->handleForKey(steerWheel.touchKey);
    if (h.valid()) {
        m_context.touchManager()->end(h, steerWheel.delayData.currentPos);
    }
    steerWheel.wheeling = false;
}

void MobaWheelToggleMode::resetState()
{
    releaseImmediately();
}
