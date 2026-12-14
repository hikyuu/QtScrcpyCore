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
    auto &steerWheel = m_game->m_ctrlSteerWheel;
    auto &mobaWheel = steerWheel.mobaWheel;

    if (QEvent::MouseButtonRelease == from->type()) {
        // Toggle mode ignores mouse release completely.
        return true;
    }
    if (QEvent::MouseButtonPress != from->type() && QEvent::MouseButtonDblClick != from->type()) {
        return true;
    }

    const KeyMap::KeyMapNode &wheelNode = m_game->m_keyMap.getMobaWheelMap();
    const KeyMap::KeyNode &releaseKey = wheelNode.data.mobaWheel.releaseKey;
    if (releaseKey.type == KeyMap::AT_MOUSE && releaseKey.key == from->button()) {
        releaseImmediately();
        return true;
    }

    if (wheelNode.data.mobaWheel.keyNode.key != from->button()) {
        return true;
    }

    mobaWheel.localPos = from->localPos();

    if (!steerWheel.wheeling) {
        clearDelayQueue();
        steerWheel.touchKey = from->button();
        steerWheel.centerPos = mobaWheel.wheelCenterPos;
        steerWheel.delayData.currentPos = mobaWheel.wheelCenterPos;
        steerWheel.delayData.pressedNum = 0;
        steerWheel.delayData.historyPoints.clear();

        const int id = m_game->m_touchInjector->attachIdForKey(steerWheel.touchKey);
        m_game->m_touchInjector->downId(id, mobaWheel.wheelCenterPos);
        qDebug() << "moba wheel toggle down id:" << id << " pos:" << mobaWheel.wheelCenterPos;

        steerWheel.wheeling = true;
        steerWheel.mobaWheel.mouseWheeling = false;
        steerWheel.mobaWheel.buttonPressed = false;
        steerWheel.mobaWheel.mouseMapping = true;
        steerWheel.lastDirectionKeyTime = 0;
        m_game->m_mobaMouseMovePending = true;
        return true;
    }

    mobaWheel.mouseMapping = !mobaWheel.mouseMapping;
    if (mobaWheel.mouseMapping) {
        clearDelayQueue();
        mobaWheel.localPos = from->localPos();
        steerWheel.lastDirectionKeyTime = 0;
        m_game->m_mobaMouseMovePending = true;
    } else {
        clearDelayQueue();
        m_game->m_mobaMouseMovePending = false;
    }
    return true;
}

bool MobaWheelToggleMode::onMouseMove(const QMouseEvent *from)
{
    auto &steerWheel = m_game->m_ctrlSteerWheel;
    auto &mobaWheel = steerWheel.mobaWheel;

    mobaWheel.localPos = from->localPos();
    if (steerWheel.wheeling && mobaWheel.mouseMapping) {
        m_game->m_mobaMouseMovePending = true;
    }
    return true;
}

void MobaWheelToggleMode::onMouseMoveInternal()
{
    auto &steerWheel = m_game->m_ctrlSteerWheel;
    auto &mobaWheel = steerWheel.mobaWheel;

    if (!steerWheel.wheeling || !mobaWheel.mouseMapping) {
        return;
    }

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

bool MobaWheelToggleMode::onKeyEvent(const QKeyEvent *from)
{
    const KeyMap::KeyMapNode &wheelNode = m_game->m_keyMap.getMobaWheelMap();
    const KeyMap::KeyNode &releaseKey = wheelNode.data.mobaWheel.releaseKey;
    if (releaseKey.type != KeyMap::AT_KEY || releaseKey.key != from->key()) {
        return false;
    }
    if (QEvent::KeyPress == from->type()) {
        releaseImmediately();
    }
    return true;
}

void MobaWheelToggleMode::onKeyboardDirectionPressed()
{
    auto &mobaWheel = m_game->m_ctrlSteerWheel.mobaWheel;
    mobaWheel.mouseMapping = false;
    m_game->m_mobaMouseMovePending = false;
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
    steerWheel.lastDirectionKeyTime = 0;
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
