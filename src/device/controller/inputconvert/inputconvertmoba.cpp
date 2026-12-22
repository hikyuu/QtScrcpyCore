#include "inputconvertmoba.h"
#include "inputconvertgame.h"
#include "inputconvertgame_utils.h"
#include "game/moba/mobawheeltogglemode.h"

// 快捷施法按压时长：先保留 30ms
static const int MOBA_QUICK_CAST_PRESS_MS = 30;

InputConvertMoba::InputConvertMoba(InputConvertGame *game) : QObject(game), m_game(game), m_toggle(new MobaWheelToggleMode(game)) {}

InputConvertMoba::~InputConvertMoba()
{
    delete m_toggle;
    m_toggle = nullptr;
}

bool InputConvertMoba::tryCancelMobaSkill(const QMouseEvent *from)
{
    const KeyMap::KeyMapNode node = m_game->m_keyMap.getKeyMapNodeMouse(from->button());
    //取消技能释放
    if (from->button() == node.data.mobaWheel.cancelSkill.key && QEvent::MouseButtonPress == from->type()) {
        const bool hadSkill = m_game->m_ctrlSteerWheel.mobaWheel.skillPressed;
        if (hadSkill) {
            m_game->m_ctrlSteerWheel.mobaWheel.skillPressed = false;
            m_game->m_ctrlSteerWheel.mobaWheel.quickCast = false;
            if (m_game->m_dragDelayData.timer && m_game->m_dragDelayData.timer->isActive()) {
                m_game->m_dragDelayData.timer->stop();
                m_game->m_dragDelayData.queueTimer.clear();
                m_game->m_dragDelayData.queuePos.clear();
            }
            m_game->m_dragDelayData.allowUp = true;
            m_game->m_dragDelayData.path = generateLinePath(m_game->m_dragDelayData.currentPos, node.data.mobaWheel.cancelSkill.pos);
            m_game->getDelayQueue(m_game->m_dragDelayData.queuePos, m_game->m_dragDelayData.queueTimer, false, 4, 0, 6, m_game->m_dragDelayData.path);
            m_game->m_dragDelayData.dragDelayUpTime = 50;
            m_game->m_dragDelayData.timer->start();
        }
        // In toggle mode the same mouse button may also be configured as
        // releaseKey; only consume it here when it actually cancelled a skill.
        if (!m_game->m_ctrlSteerWheel.mobaWheel.toggleMode) {
            return true;
        }
        return hadSkill;
    }
    return false;
}

bool InputConvertMoba::processMobaWheel(const QMouseEvent *from)
{
    if (tryCancelMobaSkill(from)) {
        return true;
    }
    if (m_game->m_ctrlSteerWheel.mobaWheel.toggleMode) {
        return m_toggle->onMouseWheel(from);
    }
    return processMobaWheelHold(from);
}

bool InputConvertMoba::processMobaWheelHold(const QMouseEvent *from)
{
    m_game->m_ctrlSteerWheel.touchKey = from->button();
    m_game->m_ctrlSteerWheel.mobaWheel.localPos = from->localPos();

    if (QEvent::MouseButtonPress == from->type()) {
        QPointF wheelPos;
        m_game->m_ctrlSteerWheel.mobaWheel.mouseWheeling = true;
        m_game->m_ctrlSteerWheel.mobaWheel.buttonPressed = true;
        QPointF localPos = from->localPos();
        if (m_game->m_ctrlSteerWheel.wheeling) {
            m_game->m_ctrlSteerWheel.wheeling = false;
            m_game->m_ctrlSteerWheel.delayData.queueTimer.clear();
            m_game->m_ctrlSteerWheel.delayData.queuePos.clear();
            m_game->m_ctrlSteerWheel.mobaWheel.localPos = localPos;
        } else {
            const int id = m_game->m_touchInjector->attachIdForKey(m_game->m_ctrlSteerWheel.touchKey);
            if (id < 0) {
                return true;
            }
            m_game->m_touchInjector->downId(id, m_game->m_ctrlSteerWheel.mobaWheel.wheelCenterPos);
            qDebug() << "moba wheel down id:" << id << " pos:" << m_game->m_ctrlSteerWheel.mobaWheel.wheelCenterPos;
            m_game->m_ctrlSteerWheel.mobaWheel.localPos = localPos;
        }
        m_game->m_mobaMouseMovePending = true;
        return true;
    }
    if (QEvent::MouseButtonRelease == from->type()) {
        m_game->m_ctrlSteerWheel.mobaWheel.buttonPressed = false;
        m_game->stopMobaWheel();
        return true;
    }
    return true;
}

void InputConvertMoba::stopMobaWheel()
{
    m_game->m_ctrlSteerWheel.delayData.queuePos.clear();
    m_game->m_ctrlSteerWheel.delayData.queueTimer.clear();

    if (m_game->m_ctrlSteerWheel.delayData.pressedNum > 0) {
        m_game->m_ctrlSteerWheel.mobaWheel.mouseWheeling = false;
        if (m_game->m_ctrlSteerWheel.wheeling) {
            return;
        }
        m_game->m_ctrlSteerWheel.wheeling = true;
        m_game->m_ctrlSteerWheel.delayData.path = generateLinePath(m_game->m_ctrlSteerWheel.delayData.currentPos, m_game->m_ctrlSteerWheel.delayData.endPos);
        m_game->getDelayQueue(
            m_game->m_ctrlSteerWheel.delayData.queuePos,
            m_game->m_ctrlSteerWheel.delayData.queueTimer,
            false,
            8,
            0,
            3,
            m_game->m_ctrlSteerWheel.delayData.path);
    } else {
        m_game->onStopMobaWheelTimer();
    }
}

bool InputConvertMoba::processMobaMouseClick(const QMouseEvent *from)
{
    const KeyMap::KeyMapNode node = m_game->m_keyMap.getKeyMapNodeMouse(from->button());
    if (KeyMap::KMT_INVALID == node.type) {
        return false;
    }
    const KeyMap::KeyMapType type = node.type;
    if (!m_game->m_keyMap.isValidMobaWheel() && type != KeyMap::KMT_MOBA_ATTACK) {
        return false;
    }
    if (from->modifiers() & Qt::ControlModifier) {
        m_game->processCustomMouseClick(from);
        return true;
    }
    switch (type) {
    case KeyMap::KMT_CLICK: {
        m_game->processMouseClick(from, node);
        return true;
    }
    case KeyMap::KMT_BURST_CLICK: {
        bool press = false;
        if (QEvent::MouseButtonPress == from->type() || QEvent::MouseButtonDblClick == from->type()) {
            press = true;
        } else if (QEvent::MouseButtonRelease == from->type()) {
            press = false;
        } else {
            return false;
        }
        m_game->processBurstClick(node, from->button(), press);
        return true;
    }
    case KeyMap::KMT_MOBA_ATTACK: {
        return processMobaAttackMouse(from, node);
    }
    default:
        return false;
    }
    return false;
}

bool InputConvertMoba::processMobaMouseMove(const QMouseEvent *from)
{
    if (QEvent::MouseMove != from->type()) {
        return false;
    }
    if (m_game->m_ctrlSteerWheel.mobaWheel.toggleMode) {
        const bool handled = m_toggle->onMouseMove(from);
        if (m_attackMode == MobaAttackMode::MouseDirection && m_attackDragging) {
            updateMobaAttackDirection(from->localPos());
        }
        return handled;
    }
    m_game->m_ctrlSteerWheel.mobaWheel.localPos = from->localPos();
    if (m_attackMode == MobaAttackMode::MouseDirection && m_attackDragging) {
        updateMobaAttackDirection(from->localPos());
    }
    m_game->m_mobaMouseMovePending = true;
    return true;
}

void InputConvertMoba::processMobaMouseMoveInternal()
{
    if (!m_game->m_mobaMouseMovePending) {
        return;
    }
    m_game->m_mobaMouseMovePending = false;
    // 处理技能
    if (m_game->m_ctrlSteerWheel.mobaWheel.skillPressed && !m_game->m_ctrlSteerWheel.mobaWheel.quickCast) {
        const double skillRatio = m_game->m_ctrlSteerWheel.mobaWheel.skillRatio;
        if (m_game->m_dragDelayData.timer->isActive()) {
            m_game->m_dragDelayData.timer->stop();
            m_game->m_dragDelayData.queueTimer.clear();
            m_game->m_dragDelayData.queuePos.clear();
        }

        const QPointF rawPos{ m_game->m_ctrlSteerWheel.mobaWheel.localPos.x() / m_game->m_showSize.width(),
                              m_game->m_ctrlSteerWheel.mobaWheel.localPos.y() / m_game->m_showSize.height() };

        const QPointF distance = m_game->calcPerspectiveSkillDistance(rawPos, m_game->m_ctrlSteerWheel.mobaWheel.characterCenterPos, skillRatio);

        const QPointF endPos{ m_game->m_dragDelayData.startPos + distance };
        const int touchId = m_game->m_touchInjector->idForKey(m_game->m_dragDelayData.pressKey);
        m_game->m_touchInjector->moveId(touchId, endPos);
        m_game->m_dragDelayData.currentPos = endPos;
        return;
    }
    if (m_game->m_ctrlSteerWheel.mobaWheel.toggleMode) {
        m_toggle->onMouseMoveInternal();
        return;
    }
    // 处理轮盘
    if (m_game->m_ctrlSteerWheel.mobaWheel.buttonPressed) {

        const double speedRatio = m_game->m_ctrlSteerWheel.mobaWheel.speedRatio;

        const QPointF rawPos{ m_game->m_ctrlSteerWheel.mobaWheel.localPos.x() / m_game->m_showSize.width(),
                              m_game->m_ctrlSteerWheel.mobaWheel.localPos.y() / m_game->m_showSize.height() };
        const QPointF distance = m_game->calcPerspectiveSkillDistance(rawPos, m_game->m_ctrlSteerWheel.mobaWheel.characterCenterPos, speedRatio);
        const QPointF endPos{ m_game->m_ctrlSteerWheel.mobaWheel.wheelCenterPos + distance };

        m_game->m_ctrlSteerWheel.mobaWheel.endPos = endPos;

        if (!m_game->m_ctrlSteerWheel.mobaWheel.mouseWheeling) {
            return;
        }

        m_game->m_ctrlSteerWheel.delayData.queueTimer.clear();
        m_game->m_ctrlSteerWheel.delayData.queuePos.clear();
        m_game->m_ctrlSteerWheel.delayData.currentPos = endPos;
        const int touchId = m_game->m_touchInjector->idForKey(m_game->m_ctrlSteerWheel.touchKey);
        m_game->m_touchInjector->moveId(touchId, endPos);
    }
}

void InputConvertMoba::processMobaSkill(const KeyMap::KeyMapNode &node, const QKeyEvent *from)
{
    bool quickCast = node.data.mobaSkill.quickCast;
    int key = from->key();
    qDebug() << "quickCast:" << quickCast;
    if (QEvent::KeyPress == from->type()) {
        if (node.data.mobaSkill.stopMove) {
            if (m_game->m_ctrlSteerWheel.mobaWheel.toggleMode) {
                m_toggle->releaseImmediately();
            } else {
                stopMobaWheel();
            }
        }
        // 技能按下：立即结束当前普攻连点触摸，并在技能交互期间禁止新的普攻 DOWN
        const quint64 pauseToken = m_game->beginSkillInteraction(from->key());
        m_game->m_ctrlSteerWheel.mobaWheel.quickCast = quickCast;
        m_game->m_ctrlSteerWheel.mobaWheel.skillPressed = true;
        const double skillRatio = node.data.mobaSkill.skillRatio;

        m_game->m_ctrlSteerWheel.mobaWheel.skillRatio = skillRatio;
        const QPointF clickPos = node.data.mobaSkill.keyNode.pos;
        m_game->m_dragDelayData.startPos = clickPos;

        if (quickCast) {
            const auto h = m_game->m_touchInjector->begin(from->key(), clickPos);
            QTimer::singleShot(MOBA_QUICK_CAST_PRESS_MS, m_game, [this, h, key, clickPos, pauseToken] {
                m_game->m_touchInjector->end(h, clickPos);
                qDebug() << "key:" << key;
                m_game->endSkillInteraction(key, pauseToken);
                m_game->m_ctrlSteerWheel.mobaWheel.skillPressed = false;
            });
            return;
        }
        m_skillPauseTokens.insert(from->key(), pauseToken);
        const int id = m_game->m_touchInjector->attachIdForKey(from->key());
        if (id < 0) {
            m_game->endSkillInteraction(from->key(), pauseToken);
            m_skillPauseTokens.remove(from->key());
            m_game->m_ctrlSteerWheel.mobaWheel.skillPressed = false;
            return;
        }
        m_game->m_touchInjector->downId(id, clickPos);
        const QPointF &localPos = m_game->m_ctrlSteerWheel.mobaWheel.localPos;
        const QPointF rawPos{ localPos.x() / m_game->m_showSize.width(), localPos.y() / m_game->m_showSize.height() };
        const QPointF distance = m_game->calcPerspectiveSkillDistance(rawPos, m_game->m_ctrlSteerWheel.mobaWheel.characterCenterPos, skillRatio);
        const QPointF endPos{ m_game->m_dragDelayData.startPos + distance };

        m_game->m_dragDelayData.allowUp = false;
        m_game->m_dragDelayData.timer = new QTimer(m_game);
        m_game->m_dragDelayData.timer->setSingleShot(true);
        connect(m_game->m_dragDelayData.timer, &QTimer::timeout, m_game, &InputConvertGame::onDragTimer);
        m_game->m_dragDelayData.pressKey = from->key();
        m_game->m_dragDelayData.queuePos.clear();
        m_game->m_dragDelayData.queueTimer.clear();

        m_game->m_dragDelayData.path = generateLinePath(clickPos, endPos);
        m_game->getDelayQueue(m_game->m_dragDelayData.queuePos, m_game->m_dragDelayData.queueTimer, false, 4, 0, 4, m_game->m_dragDelayData.path);
        m_game->m_dragDelayData.timer->start();
    } else if (QEvent::KeyRelease == from->type() && !quickCast) {
        delete m_game->m_dragDelayData.timer;
        m_game->m_dragDelayData.timer = nullptr;
        m_game->m_dragDelayData.allowUp = true;
        const int id = m_game->m_touchInjector->idForKey(from->key());
        m_game->m_touchInjector->upId(id, m_game->m_dragDelayData.currentPos);
        m_game->m_touchInjector->detachId(id);
        m_game->clearSkillInteraction(from->key());
    }
}

void InputConvertMoba::onStopMobaWheelTimer()
{
    m_game->m_ctrlSteerWheel.delayData.queueTimer.clear();
    m_game->m_ctrlSteerWheel.delayData.queuePos.clear();
    if (!m_game->m_ctrlSteerWheel.mobaWheel.mouseWheeling) {
        return;
    }
    m_game->m_ctrlSteerWheel.mobaWheel.mouseWheeling = false;
    const int id = m_game->m_touchInjector->idForKey(m_game->m_ctrlSteerWheel.touchKey);
    m_game->m_touchInjector->upId(id, m_game->m_ctrlSteerWheel.delayData.currentPos);
    m_game->m_touchInjector->detachId(id);
}

bool InputConvertMoba::processMobaWheelKey(const QKeyEvent *from)
{
    if (m_game->m_ctrlSteerWheel.mobaWheel.toggleMode) {
        return m_toggle->onKeyEvent(from);
    }
    return false;
}

void InputConvertMoba::resetToggleState()
{
    if (m_toggle) {
        m_toggle->resetState();
    }
}

void InputConvertMoba::clearSkillPauseToken(int key)
{
    m_skillPauseTokens.remove(key);
}

bool InputConvertMoba::processMobaAttackMouse(const QMouseEvent *from, const KeyMap::KeyMapNode &node)
{
    // 鼠标普攻键：按下开始连点（或修饰键目标），松开结束
    if (QEvent::MouseButtonPress == from->type() || QEvent::MouseButtonDblClick == from->type()) {
        handleMobaAttackPress(node, from->button(), from->modifiers(), from->localPos());
        return true;
    }
    if (QEvent::MouseButtonRelease == from->type()) {
        handleMobaAttackRelease(from->button());
        return true;
    }
    return false;
}

void InputConvertMoba::processMobaAttackKey(const KeyMap::KeyMapNode &node, const QKeyEvent *from)
{
    if (QEvent::KeyPress == from->type()) {
        handleMobaAttackPress(node, from->key(), from->modifiers(), m_game->m_ctrlSteerWheel.mobaWheel.localPos);
    } else if (QEvent::KeyRelease == from->type()) {
        handleMobaAttackRelease(from->key());
    }
}

bool InputConvertMoba::handleMobaAttackDirectionKey(const QKeyEvent *from)
{
    if (QEvent::KeyPress != from->type() && QEvent::KeyRelease != from->type()) {
        return false;
    }
    // 方位键独立于普攻键：按下以鼠标方向开始普攻拖动，松开直接释放普攻触摸
    const QList<KeyMap::KeyMapNode> attackNodes = m_game->m_keyMap.getKeyMapNodeByType(KeyMap::KMT_MOBA_ATTACK);
    for (const auto &node : attackNodes) {
        const KeyMap::KeyNode &directionKey = node.data.mobaAttack.directionKey;
        if (directionKey.type != KeyMap::AT_KEY || directionKey.key != from->key()) {
            continue;
        }
        if (QEvent::KeyRelease == from->type()) {
            handleMobaAttackRelease(from->key());
            return true;
        }
        // 若已有普攻循环在跑，先结束旧触摸，再进入方位拖动模式
        if (m_attackKey != 0) {
            stopMobaAttack();
        }
        const auto &attack = node.data.mobaAttack;
        m_attackKey = from->key();
        m_attackMode = MobaAttackMode::MouseDirection;
        m_attackBasePos = attack.attackPos;
        m_attackEndPos = attack.attackPos;
        m_attackSkillRatio = attack.skillRatio;
        const int id = m_game->m_touchInjector->attachIdForKey(m_attackKey);
        if (id < 0) {
            m_attackKey = 0;
            m_attackMode = MobaAttackMode::None;
            syncAttackCursorState();
            return true;
        }
        m_game->m_touchInjector->downId(id, attack.attackPos);
        m_attackDragging = true;
        updateMobaAttackDirection(m_game->m_ctrlSteerWheel.mobaWheel.localPos);
        qDebug() << "moba attack mode: mouse direction" << "key:" << from->key();
        syncAttackCursorState();
        return true;
    }
    return false;
}

bool InputConvertMoba::handleMobaAttackModifierKey(const QKeyEvent *from)
{
    if (QEvent::KeyPress != from->type() && QEvent::KeyRelease != from->type()) {
        return false;
    }
    // 记录 Shift/Alt 的按住状态；普攻循环进行中时立即按新修饰键状态切换目标
    const bool pressed = (QEvent::KeyPress == from->type());
    if (from->key() == Qt::Key_Shift) {
        m_attackShiftHeld = pressed;
    } else if (from->key() == Qt::Key_Alt) {
        m_attackAltHeld = pressed;
    } else {
        return false;
    }
    if (m_attackKey != 0) {
        if (!m_attackDragging) {
            switchMobaAttackTarget();
        }
        return true;
    }
    return false;
}

void InputConvertMoba::startMobaAttackLoop(const int key, const MobaAttackMode mode, const QPointF &clickPos)
{
    m_attackMode = mode;
    m_attackBasePos = clickPos;
    m_attackEndPos = clickPos;
    int clickInterval = m_attackRate > 0 ? static_cast<int>(1000.0 / m_attackRate) : 100;
    if (clickInterval < 100) {
        clickInterval = 100;
    }
    // 每次启动/切换目标都分配新的连点 token，旧定时器回调会自动失效，避免重复连点
    m_game->m_burstClickKeySet.insert(key);
    m_game->m_burstClickToken.insert(key, ++m_game->m_burstClickSerial);
    m_game->cycleClick(clickPos, clickInterval, key);
    qDebug() << "moba attack mode:" << static_cast<int>(mode) << "pos:" << clickPos;
}

void InputConvertMoba::switchMobaAttackTarget()
{
    if (m_attackKey == 0 || m_attackDragging) {
        return;
    }
    // 目标优先级：Shift 小兵 > Alt 拆塔 > 默认普攻中心
    MobaAttackMode mode = MobaAttackMode::Attack;
    QPointF clickPos = m_attackAttackPos;
    if (m_attackShiftHeld) {
        mode = MobaAttackMode::Minion;
        clickPos = m_attackMinionPos;
    } else if (m_attackAltHeld) {
        mode = MobaAttackMode::Tower;
        clickPos = m_attackTowerPos;
    }
    if (mode == m_attackMode) {
        return;
    }
    // 保持普攻键按下身份不变，停止旧坐标连点并立即在新坐标重启循环
    const int key = m_attackKey;
    stopMobaAttack();
    m_attackKey = key;
    startMobaAttackLoop(key, mode, clickPos);
    syncAttackCursorState();
}

void InputConvertMoba::handleMobaAttackPress(const KeyMap::KeyMapNode &node, const int key, const Qt::KeyboardModifiers modifiers, const QPointF &localPos)
{
    Q_UNUSED(localPos);
    if (m_attackKey != 0) {
        stopMobaAttack();
    }
    m_attackKey = key;
    m_attackHoldKey = key;
    m_attackDragging = false;
    // 缓存节点坐标/频率，后续按下或松开修饰键时无需重新查表即可切换目标
    const auto &attack = node.data.mobaAttack;
    m_attackAttackPos = attack.attackPos;
    m_attackMinionPos = attack.minionPos;
    m_attackTowerPos = attack.towerPos;
    m_attackRate = attack.rate;
    m_attackShiftHeld = modifiers.testFlag(Qt::ShiftModifier);
    m_attackAltHeld = modifiers.testFlag(Qt::AltModifier);

    if (m_attackShiftHeld) {
        startMobaAttackLoop(key, MobaAttackMode::Minion, m_attackMinionPos);
    } else if (m_attackAltHeld) {
        startMobaAttackLoop(key, MobaAttackMode::Tower, m_attackTowerPos);
    } else {
        startMobaAttackLoop(key, MobaAttackMode::Attack, m_attackAttackPos);
    }
    syncAttackCursorState();
}

void InputConvertMoba::handleMobaAttackRelease(const int key)
{
    // 普攻键抬起先清除按住标记；如果此时正在方位拖动（先按普攻再按 Space），
    // 只记录松开，让 Space 释放时不再恢复循环，不打断当前方位触摸
    if (m_attackHoldKey == key) {
        m_attackHoldKey = 0;
    }
    if (m_attackKey != key) {
        return;
    }
    // 方位模式抬起拖动触摸；循环模式从集合移除后，由已触发的定时器收尾抬起
    const bool wasDragging = m_attackDragging;
    if (wasDragging) {
        const int id = m_game->m_touchInjector->idForKey(key);
        if (id >= 0) {
            m_game->m_touchInjector->upId(id, m_attackEndPos);
            m_game->m_touchInjector->detachId(id);
        }
    } else {
        m_game->m_burstClickKeySet.remove(key);
    }
    m_attackDragging = false;
    m_attackMode = MobaAttackMode::None;
    m_attackKey = 0;
    m_attackBasePos = QPointF();
    m_attackEndPos = QPointF();

    // Space 抬起时普攻键仍处于按下状态：按当前修饰键恢复对应坐标的循环点击
    if (wasDragging && m_attackHoldKey != 0) {
        const int holdKey = m_attackHoldKey;
        MobaAttackMode mode = MobaAttackMode::Attack;
        QPointF clickPos = m_attackAttackPos;
        if (m_attackShiftHeld) {
            mode = MobaAttackMode::Minion;
            clickPos = m_attackMinionPos;
        } else if (m_attackAltHeld) {
            mode = MobaAttackMode::Tower;
            clickPos = m_attackTowerPos;
        }
        m_attackKey = holdKey;
        startMobaAttackLoop(holdKey, mode, clickPos);
    }
    syncAttackCursorState();
}

void InputConvertMoba::stopMobaAttack()
{
    // 强制结束当前普攻（切换目标、失焦、重载 keymap 时使用），立即抬起触摸
    if (m_attackKey != 0) {
        const int id = m_game->m_touchInjector->idForKey(m_attackKey);
        if (id >= 0) {
            m_game->m_touchInjector->upId(id, m_attackEndPos);
            m_game->m_touchInjector->detachId(id);
        }
        m_game->m_burstClickKeySet.remove(m_attackKey);
    }
    m_attackDragging = false;
    m_attackMode = MobaAttackMode::None;
    m_attackKey = 0;
    m_attackBasePos = QPointF();
    m_attackEndPos = QPointF();
}

void InputConvertMoba::resetMobaAttackState()
{
    stopMobaAttack();
    syncAttackCursorState();
    m_skillPauseTokens.clear();
    m_attackHoldKey = 0;
    m_attackShiftHeld = false;
    m_attackAltHeld = false;
}

void InputConvertMoba::syncAttackCursorState()
{
    if (!m_game) {
        return;
    }
    m_game->setAttackCursorActive(m_attackKey != 0);
}

void InputConvertMoba::updateMobaAttackDirection(const QPointF &localPos)
{
    if (m_attackMode != MobaAttackMode::MouseDirection || !m_attackDragging) {
        return;
    }
    const QSize showSize = m_game->m_showSize;
    if (showSize.width() <= 0 || showSize.height() <= 0) {
        return;
    }
    // 与技能瞄准共用 calcPerspectiveSkillDistance：拖动距离随鼠标离角色中心距离缩放，避免固定半径放大
    QPointF centerPos(0.5, 0.5);
    if (m_game->m_keyMap.isValidMobaWheel()) {
        centerPos = m_game->m_ctrlSteerWheel.mobaWheel.characterCenterPos;
    }
    const QPointF rawPos{ localPos.x() / showSize.width(), localPos.y() / showSize.height() };
    const QPointF distance = m_game->calcPerspectiveSkillDistance(rawPos, centerPos, m_attackSkillRatio);
    const QPointF endPos = m_attackBasePos + distance;
    m_attackEndPos = endPos;
    const int id = m_game->m_touchInjector->idForKey(m_attackKey);
    m_game->m_touchInjector->moveId(id, endPos);
}
