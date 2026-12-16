#include "mobawheeltogglemode.h"
#include "../../inputconvertgame.h"

#include <QDebug>
#include <QKeyEvent>
#include <QMouseEvent>

MobaWheelToggleMode::MobaWheelToggleMode(InputConvertGame *game) : m_game(game)
{
}

MobaWheelToggleMode::~MobaWheelToggleMode() = default;

void MobaWheelToggleMode::clearDelayQueue()
{
    auto &delayData = m_game->m_ctrlSteerWheel.delayData;
    delayData.queuePos.clear();
    delayData.queueTimer.clear();
    delayData.msAccum = 0;
}

bool MobaWheelToggleMode::onMouseWheel(const QMouseEvent *from)
{
    if (QEvent::MouseButtonPress != from->type()) {
        // Toggle mode judges clicks on press only; release/double-click are ignored.
        return true;
    }

    const KeyMap::KeyMapNode &wheelNode = m_game->m_keyMap.getMobaWheelMap();
    const KeyMap::KeyNode &releaseKey = wheelNode.data.mobaWheel.releaseKey;
    if (releaseKey.type == KeyMap::AT_MOUSE && releaseKey.key == from->button()) {
        releaseImmediately();
        return true;
    }
    const KeyMap::KeyNode &keyNode = wheelNode.data.mobaWheel.keyNode;
    if (keyNode.type == KeyMap::AT_MOUSE && keyNode.key == from->button()) {
        activatePointerMapping(from->localPos(), from->button());
        return true;
    }
    const KeyMap::KeyNode &latchKey = wheelNode.data.mobaWheel.latchKey;
    if (latchKey.type == KeyMap::AT_MOUSE && latchKey.key == from->button()) {
        toggleDirectionLatch();
        return true;
    }
    return true;
}

void MobaWheelToggleMode::activatePointerMapping(const QPointF &localPos, int touchKey)
{
    auto &steerWheel = m_game->m_ctrlSteerWheel;
    auto &mobaWheel = steerWheel.mobaWheel;

    mobaWheel.localPos = localPos;

    if (!steerWheel.wheeling) {
        clearDelayQueue();
        steerWheel.touchKey = touchKey;
        steerWheel.centerPos = mobaWheel.wheelCenterPos;
        steerWheel.delayData.currentPos = mobaWheel.wheelCenterPos;
        steerWheel.delayData.pressedNum = 0;
        steerWheel.delayData.historyPoints.clear();

        const int id = m_game->m_touchInjector->attachIdForKey(steerWheel.touchKey);
        m_game->m_touchInjector->downId(id, mobaWheel.wheelCenterPos);
        qDebug() << "moba wheel toggle down id:" << id << " pos:" << mobaWheel.wheelCenterPos;
        steerWheel.wheeling = true;
    }

    // 点击（按下判定）幂等进入指针映射方位：重复点击始终保持在指针映射状态
    clearDelayQueue();
    m_directionLatched = false;
    steerWheel.mobaWheel.mouseWheeling = false;
    steerWheel.mobaWheel.buttonPressed = false;
    steerWheel.mobaWheel.mouseMapping = true;
    m_game->m_mobaMouseMovePending = true;
}

bool MobaWheelToggleMode::onMouseMove(const QMouseEvent *from)
{
    auto &steerWheel = m_game->m_ctrlSteerWheel;
    auto &mobaWheel = steerWheel.mobaWheel;

    mobaWheel.localPos = from->localPos();
    if (steerWheel.wheeling && mobaWheel.mouseMapping && !m_directionLatched) {
        m_game->m_mobaMouseMovePending = true;
    }
    return true;
}

void MobaWheelToggleMode::applyMappedDirection()
{
    auto &steerWheel = m_game->m_ctrlSteerWheel;
    auto &mobaWheel = steerWheel.mobaWheel;

    const double speedRatio = mobaWheel.speedRatio;
    const QPointF rawPos{ mobaWheel.localPos.x() / m_game->m_showSize.width(),
                          mobaWheel.localPos.y() / m_game->m_showSize.height() };
    const QPointF distance = m_game->calcPerspectiveSkillDistance(rawPos, mobaWheel.characterCenterPos, speedRatio);
    const QPointF endPos{ mobaWheel.wheelCenterPos + distance };

    mobaWheel.endPos = endPos;

    clearDelayQueue();
    steerWheel.delayData.currentPos = endPos;
    const int touchId = m_game->m_touchInjector->idForKey(steerWheel.touchKey);
    m_game->m_touchInjector->moveId(touchId, endPos);
}

void MobaWheelToggleMode::onMouseMoveInternal()
{
    auto &steerWheel = m_game->m_ctrlSteerWheel;
    auto &mobaWheel = steerWheel.mobaWheel;

    if (!steerWheel.wheeling || !mobaWheel.mouseMapping || m_directionLatched) {
        return;
    }

    applyMappedDirection();
}

void MobaWheelToggleMode::toggleDirectionLatch()
{
    auto &steerWheel = m_game->m_ctrlSteerWheel;
    auto &mobaWheel = steerWheel.mobaWheel;

    if (!steerWheel.wheeling || !mobaWheel.mouseMapping) {
        return;
    }

    if (!m_directionLatched) {
        // 锁存前先把当前指针方位落到轮盘，之后鼠标移动不再改变方向
        applyMappedDirection();
        m_directionLatched = true;
        m_game->m_mobaMouseMovePending = false;
        qDebug() << "moba wheel direction latched, pos:" << mobaWheel.endPos;
    } else {
        m_directionLatched = false;
        m_game->m_mobaMouseMovePending = true;
        qDebug() << "moba wheel direction unlatched";
    }
}

bool MobaWheelToggleMode::onKeyEvent(const QKeyEvent *from)
{
    const KeyMap::KeyMapNode &wheelNode = m_game->m_keyMap.getMobaWheelMap();
    const KeyMap::KeyNode &releaseKey = wheelNode.data.mobaWheel.releaseKey;
    if (releaseKey.type == KeyMap::AT_KEY && releaseKey.key == from->key()) {
        if (QEvent::KeyPress == from->type()) {
            releaseImmediately();
        }
        return true;
    }
    const KeyMap::KeyNode &keyNode = wheelNode.data.mobaWheel.keyNode;
    if (keyNode.type == KeyMap::AT_KEY && keyNode.key == from->key()) {
        if (QEvent::KeyPress == from->type()) {
            activatePointerMapping(m_game->m_ctrlSteerWheel.mobaWheel.localPos, from->key());
        }
        return true;
    }
    const KeyMap::KeyNode &latchKey = wheelNode.data.mobaWheel.latchKey;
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
    auto &steerWheel = m_game->m_ctrlSteerWheel;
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
    m_game->m_mobaMouseMovePending = false;

    if (!steerWheel.wheeling) {
        return;
    }

    const int id = m_game->m_touchInjector->idForKey(steerWheel.touchKey);
    if (id >= 0) {
        m_game->m_touchInjector->upId(id, steerWheel.delayData.currentPos);
        m_game->m_touchInjector->detachId(id);
    }
    steerWheel.wheeling = false;
}

void MobaWheelToggleMode::resetState()
{
    releaseImmediately();
}
