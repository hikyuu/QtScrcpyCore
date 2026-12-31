#include "inputconvertmoba.h"
#include "inputconvertgame.h"
#include "inputconvertgame_utils.h"
#include "game/attackgesture.h"
#include "game/moba/mobawheeltogglemode.h"

// 快捷施法按压时长：先保留 30ms
static const int MOBA_QUICK_CAST_PRESS_MS = 30;

InputConvertMoba::InputConvertMoba(InputConvertGame *game, GameInputContext &context, AttackGesture &attack)
    : QObject(game), m_context(context), m_game(game), m_attack(attack), m_toggle(new MobaWheelToggleMode(context))
{
}

InputConvertMoba::~InputConvertMoba()
{
    delete m_toggle;
    m_toggle = nullptr;
}

bool InputConvertMoba::handleMobaInteractionKey(const QKeyEvent *from)
{
    trackMobaCtrlCursorKey(from);
    // 顺序敏感：方位键与普攻修饰键先于轮盘修饰键处理
    if (handleMobaAttackDirectionKey(from)) {
        return true;
    }
    if (handleMobaAttackModifierKey(from)) {
        return true;
    }
    return handleMobaWheelModifierKey(from);
}

void InputConvertMoba::trackMobaCtrlCursorKey(const QKeyEvent *from)
{
    if (from->key() != Qt::Key_Control) {
        return;
    }
    if (QEvent::KeyPress != from->type() && QEvent::KeyRelease != from->type()) {
        return;
    }
    if (!m_context.keyMap().moba() || !m_game) {
        return;
    }
    m_game->setCtrlCursorActive(QEvent::KeyPress == from->type());
}

bool InputConvertMoba::isMobaSkillAiming() const
{
    return m_attack.skillActive() && !m_context.steerWheel().mobaWheel.quickCast;
}

void InputConvertMoba::cancelMobaSkill(const KeyMap::KeyNode &cancelSkill)
{
    m_attack.setSkillActive(false);
    m_context.steerWheel().mobaWheel.quickCast = false;
    if (m_context.dragDelay().timer && m_context.dragDelay().timer->isActive()) {
        m_context.dragDelay().timer->stop();
        m_context.dragDelay().queueTimer.clear();
        m_context.dragDelay().queuePos.clear();
    }
    m_context.dragDelay().allowUp = true;
    m_context.dragDelay().path = generateLinePath(m_context.dragDelay().currentPos, cancelSkill.pos);
    GameInputContext::getDelayQueue(m_context.dragDelay().queuePos, m_context.dragDelay().queueTimer, false, 4, 0, 6, m_context.dragDelay().path);
    m_context.dragDelay().dragDelayUpTime = 50;
    if (m_context.dragDelay().timer) {
        m_context.dragDelay().timer->start();
    }
}

bool InputConvertMoba::tryCancelMobaSkill(const QMouseEvent *from)
{
    const KeyMap::KeyMapNode *node = m_context.keyMap().nodeForMouseButton(from->button());
    if (!node || node->type != KeyMap::KMT_MOBA_WHEEL) {
        return false;
    }
    const auto &mobaWheel = node->data.mobaWheel;
    const bool isPress = QEvent::MouseButtonPress == from->type();
    const bool isWheelKey = mobaWheel.keyNode.type == KeyMap::AT_MOUSE && from->button() == mobaWheel.keyNode.key;
    // 轮盘键已在施法方向映射中用于取消施法，其抬起事件直接吞掉，避免再走轮盘抬起逻辑
    if (isWheelKey && !isPress && m_wheelCancelButton == from->button()) {
        m_wheelCancelButton = Qt::NoButton;
        return true;
    }
    const bool isCancelKey = mobaWheel.cancelSkill.type == KeyMap::AT_MOUSE && from->button() == mobaWheel.cancelSkill.key;
    if (!isPress || (!isCancelKey && !isWheelKey)) {
        return false;
    }
    // 技能施法键按下并映射方向时，轮盘键也作为取消施法键；其余状态仍保留轮盘功能
    if (isWheelKey && !isMobaSkillAiming()) {
        return false;
    }
    const bool hadSkill = m_attack.skillActive();
    if (hadSkill) {
        cancelMobaSkill(mobaWheel.cancelSkill);
    }
    if (isWheelKey && hadSkill) {
        m_wheelCancelButton = from->button();
        return true;
    }
    // In toggle mode the same mouse button may also be configured as
    // releaseKey; only consume it here when it actually cancelled a skill.
    if (!m_context.steerWheel().mobaWheel.toggleMode) {
        return true;
    }
    return hadSkill;
}

bool InputConvertMoba::processMobaWheel(const QMouseEvent *from)
{
    if (tryCancelMobaSkill(from)) {
        return true;
    }
    if (m_context.steerWheel().mobaWheel.toggleMode) {
        return m_toggle->onMouseWheel(from);
    }
    return processMobaWheelHold(from);
}

bool InputConvertMoba::processMobaWheelHold(const QMouseEvent *from)
{
    m_context.steerWheel().touchKey = from->button();
    m_context.steerWheel().mobaWheel.localPos = from->localPos();

    if (QEvent::MouseButtonPress == from->type()) {
        QPointF wheelPos;
        m_context.steerWheel().mobaWheel.mouseWheeling = true;
        m_context.steerWheel().mobaWheel.buttonPressed = true;
        QPointF localPos = from->localPos();
        if (m_context.steerWheel().wheeling) {
            m_context.steerWheel().wheeling = false;
            m_context.steerWheel().delayData.queueTimer.clear();
            m_context.steerWheel().delayData.queuePos.clear();
            m_context.steerWheel().mobaWheel.localPos = localPos;
        } else {
            const auto h = m_context.touchManager()->begin(m_context.steerWheel().touchKey, m_context.steerWheel().mobaWheel.wheelCenterPos);
            if (!h.valid()) {
                return true;
            }
            qDebug() << "moba wheel down id:" << h.id << " pos:" << m_context.steerWheel().mobaWheel.wheelCenterPos;
            m_context.steerWheel().mobaWheel.localPos = localPos;
        }
        m_context.setMobaMouseMovePending(true);
        m_context.ensureLoopTimerRunning();
        return true;
    }
    if (QEvent::MouseButtonRelease == from->type()) {
        m_context.steerWheel().mobaWheel.buttonPressed = false;
        stopMobaWheel();
        return true;
    }
    return true;
}

void InputConvertMoba::stopMobaWheel()
{
    m_context.steerWheel().delayData.queuePos.clear();
    m_context.steerWheel().delayData.queueTimer.clear();

    if (m_context.steerWheel().delayData.pressedNum > 0) {
        m_context.steerWheel().mobaWheel.mouseWheeling = false;
        if (m_context.steerWheel().wheeling) {
            return;
        }
        m_context.steerWheel().wheeling = true;
        m_context.steerWheel().delayData.path = generateLinePath(m_context.steerWheel().delayData.currentPos, m_context.steerWheel().delayData.endPos);
        GameInputContext::getDelayQueue(
            m_context.steerWheel().delayData.queuePos,
            m_context.steerWheel().delayData.queueTimer,
            false,
            8,
            0,
            3,
            m_context.steerWheel().delayData.path);
        m_context.ensureLoopTimerRunning();
    } else {
        onStopMobaWheelTimer();
    }
}

bool InputConvertMoba::processMobaMouseClick(const QMouseEvent *from)
{
    const bool isLeft = from->button() == Qt::LeftButton;
    const bool isPress = QEvent::MouseButtonPress == from->type() || QEvent::MouseButtonDblClick == from->type();
    const bool isRelease = QEvent::MouseButtonRelease == from->type();
    // Ctrl+左键建立的触摸：无论 Ctrl 是否仍按住，后续抬起都交给自定义点击逻辑收尾
    if (m_customTouching && isLeft) {
        m_context.processCustomMouseClick(from);
        if (isRelease) {
            m_customTouching = false;
        }
        return true;
    }
    const KeyMap::KeyMapNode *node = m_context.keyMap().nodeForMouseButton(from->button());
    if (!node) {
        return false;
    }
    const KeyMap::KeyMapType type = node->type;
    if (!m_context.keyMap().mobaWheel() && type != KeyMap::KMT_MOBA_ATTACK) {
        return false;
    }
    // Ctrl+左键：直接在鼠标位置注入触摸并支持按住拖动
    if (from->modifiers() & Qt::ControlModifier) {
        m_context.processCustomMouseClick(from);
        if (isLeft && isPress) {
            m_customTouching = true;
        }
        return true;
    }
    switch (type) {
    case KeyMap::KMT_CLICK: {
        m_context.processMouseClick(from, *node);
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
        if (press) {
            m_attack.startBurst(from->button(), node->data.burstClick.keyNode.pos, node->data.burstClick.rate);
        } else {
            m_attack.stopBurst(from->button());
        }
        return true;
    }
    case KeyMap::KMT_MOBA_ATTACK: {
        return processMobaAttackMouse(from, *node);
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
    if (m_customTouching) {
        m_context.processCustomMouseClick(from);
    }
    if (m_context.steerWheel().mobaWheel.toggleMode) {
        const bool handled = m_toggle->onMouseMove(from);
        if (m_attack.directionDragging()) {
            updateMobaAttackDirection(from->localPos());
        }
        return handled;
    }
    m_context.steerWheel().mobaWheel.localPos = from->localPos();
    if (m_attack.directionDragging()) {
        updateMobaAttackDirection(from->localPos());
    }
    m_context.setMobaMouseMovePending(true);
    m_context.ensureLoopTimerRunning();
    return true;
}

void InputConvertMoba::processMobaMouseMoveInternal()
{
    if (!m_context.mobaMouseMovePending()) {
        return;
    }
    m_context.setMobaMouseMovePending(false);
    // 处理技能
    if (m_attack.skillActive() && !m_context.steerWheel().mobaWheel.quickCast) {
        const double skillRatio = m_context.steerWheel().mobaWheel.skillRatio;
        if (m_context.dragDelay().timer->isActive()) {
            m_context.dragDelay().timer->stop();
            m_context.dragDelay().queueTimer.clear();
            m_context.dragDelay().queuePos.clear();
        }

        const QPointF rawPos{ m_context.steerWheel().mobaWheel.localPos.x() / m_context.showSize().width(),
                              m_context.steerWheel().mobaWheel.localPos.y() / m_context.showSize().height() };

        const QPointF distance = GameInputContext::calcPerspectiveSkillDistance(rawPos, m_context.steerWheel().mobaWheel.characterCenterPos, skillRatio);

        const QPointF endPos{ m_context.dragDelay().startPos + distance };
        m_context.touchManager()->move(m_context.touchManager()->handleForKey(m_context.dragDelay().pressKey), endPos);
        m_context.dragDelay().currentPos = endPos;
        return;
    }
    if (m_context.steerWheel().mobaWheel.toggleMode) {
        m_toggle->onMouseMoveInternal();
        return;
    }
    // 处理轮盘
    if (m_context.steerWheel().mobaWheel.buttonPressed) {

        const double speedRatio = m_context.steerWheel().mobaWheel.speedRatio;

        const QPointF rawPos{ m_context.steerWheel().mobaWheel.localPos.x() / m_context.showSize().width(),
                              m_context.steerWheel().mobaWheel.localPos.y() / m_context.showSize().height() };
        const QPointF distance = GameInputContext::calcPerspectiveSkillDistance(rawPos, m_context.steerWheel().mobaWheel.characterCenterPos, speedRatio);
        const QPointF endPos{ m_context.steerWheel().mobaWheel.wheelCenterPos + distance };

        m_context.steerWheel().mobaWheel.endPos = endPos;

        if (!m_context.steerWheel().mobaWheel.mouseWheeling) {
            return;
        }

        m_context.steerWheel().delayData.queueTimer.clear();
        m_context.steerWheel().delayData.queuePos.clear();
        m_context.steerWheel().delayData.currentPos = endPos;
        m_context.touchManager()->move(m_context.touchManager()->handleForKey(m_context.steerWheel().touchKey), endPos);
    }
}

void InputConvertMoba::processMobaSkill(const KeyMap::KeyMapNode &node, const QKeyEvent *from, bool quickCastBinding)
{
    if (QEvent::KeyRelease == from->type()) {
        handleMobaSkillRelease(from);
        return;
    }
    if (QEvent::KeyPress != from->type()) {
        return;
    }
    const bool quickCast = node.data.mobaSkill.quickCast || quickCastBinding;
    // 快速施法组合键使用“物理键 + 修饰掩码”作为独立触摸/暂停令牌键，避免与普通技能键冲突
    const int key = quickCastBinding ? KeyMap::bindingKey(from->key(), from->modifiers()) : from->key();
    qDebug() << "quickCast:" << quickCast;
    if (node.data.mobaSkill.stopMove) {
        if (m_context.steerWheel().mobaWheel.toggleMode) {
            m_toggle->releaseImmediately();
        } else {
            stopMobaWheel();
        }
    }
    // 技能按下：立即结束当前普攻连点触摸，并在技能交互期间禁止新的普攻 DOWN
    const quint64 pauseToken = m_attack.beginSkillInteraction(key);
    m_context.steerWheel().mobaWheel.quickCast = quickCast;
    m_attack.setSkillActive(true);
    const double skillRatio = node.data.mobaSkill.skillRatio;

    m_context.steerWheel().mobaWheel.skillRatio = skillRatio;
    const QPointF clickPos = node.data.mobaSkill.keyNode.pos;
    m_context.dragDelay().startPos = clickPos;

    if (quickCast) {
        m_activeSkillPresses.insert(key, { from->key(), key, true });
        const auto h = m_context.touchManager()->begin(key, clickPos);
        QTimer::singleShot(MOBA_QUICK_CAST_PRESS_MS, m_game, [this, h, key, clickPos, pauseToken] {
            m_context.touchManager()->end(h, clickPos);
            qDebug() << "key:" << key;
            m_activeSkillPresses.remove(key);
            m_attack.endSkillInteraction(key, pauseToken);
            m_attack.setSkillActive(false);
        });
        return;
    }
    const auto h = m_context.touchManager()->begin(key, clickPos);
    if (!h.valid()) {
        m_attack.endSkillInteraction(key, pauseToken);
        m_attack.setSkillActive(false);
        return;
    }
    m_activeSkillPresses.insert(key, { from->key(), key, false });
    const QPointF &localPos = m_context.steerWheel().mobaWheel.localPos;
    const QPointF rawPos{ localPos.x() / m_context.showSize().width(), localPos.y() / m_context.showSize().height() };
    const QPointF distance = GameInputContext::calcPerspectiveSkillDistance(rawPos, m_context.steerWheel().mobaWheel.characterCenterPos, skillRatio);
    const QPointF endPos{ m_context.dragDelay().startPos + distance };

    auto &dragDelay = m_context.dragDelay();
    dragDelay.allowUp = false;
    dragDelay.timer = m_context.createDragDelayTimer();
    m_context.dragDelay().pressKey = key;
    m_context.dragDelay().queuePos.clear();
    m_context.dragDelay().queueTimer.clear();

    m_context.dragDelay().path = generateLinePath(clickPos, endPos);
    GameInputContext::getDelayQueue(m_context.dragDelay().queuePos, m_context.dragDelay().queueTimer, false, 4, 0, 4, m_context.dragDelay().path);
    m_context.dragDelay().timer->start();
}

bool InputConvertMoba::handleMobaSkillRelease(const QKeyEvent *from)
{
    if (!from || QEvent::KeyRelease != from->type() || m_activeSkillPresses.isEmpty()) {
        return false;
    }
    const int physicalKey = from->key();
    int exactBinding = KeyMap::bindingKey(physicalKey, from->modifiers());
    auto it = m_activeSkillPresses.find(exactBinding);
    if (it == m_activeSkillPresses.end() && exactBinding != physicalKey) {
        it = m_activeSkillPresses.find(physicalKey);
    }
    if (it == m_activeSkillPresses.end()) {
        // 修饰键先于主键松开时，按物理键回退匹配仍处于按下状态的技能
        for (auto scan = m_activeSkillPresses.begin(); scan != m_activeSkillPresses.end(); ++scan) {
            if (scan.value().physicalKey == physicalKey) {
                it = scan;
                break;
            }
        }
    }
    if (it == m_activeSkillPresses.end()) {
        return false;
    }
    const MobaSkillPressState state = it.value();
    m_activeSkillPresses.erase(it);
    if (state.quickCast) {
        // 快速施法由按下时的定时器统一抬起触摸并结束暂停令牌
        return true;
    }
    const int bindingKey = state.bindingKey;
    if (m_context.dragDelay().timer) {
        delete m_context.dragDelay().timer;
        m_context.dragDelay().timer = nullptr;
    }
    m_context.dragDelay().allowUp = true;
    m_context.touchManager()->end(m_context.touchManager()->handleForKey(bindingKey), m_context.dragDelay().currentPos);
    m_attack.clearSkillInteraction(bindingKey);
    return true;
}

void InputConvertMoba::onStopMobaWheelTimer()
{
    m_context.steerWheel().delayData.queueTimer.clear();
    m_context.steerWheel().delayData.queuePos.clear();
    if (!m_context.steerWheel().mobaWheel.mouseWheeling) {
        return;
    }
    m_context.steerWheel().mobaWheel.mouseWheeling = false;
    m_context.touchManager()->end(m_context.touchManager()->handleForKey(m_context.steerWheel().touchKey), m_context.steerWheel().delayData.currentPos);
    // mouseWheeling 解除后，方向盘若仍处于 wheeling 状态，需要 8ms 循环执行收尾抬起
    m_context.ensureLoopTimerRunning();
}

bool InputConvertMoba::tryCancelMobaSkillByKey(const QKeyEvent *from)
{
    if (QEvent::KeyPress != from->type() || !isMobaSkillAiming()) {
        return false;
    }
    const KeyMap::MobaWheelSettings *mobaWheel = m_context.keyMap().mobaWheel();
    if (!mobaWheel) {
        return false;
    }
    const KeyMap::KeyNode &keyNode = mobaWheel->keyNode;
    if (keyNode.type != KeyMap::AT_KEY || keyNode.key != from->key()) {
        return false;
    }
    cancelMobaSkill(mobaWheel->cancelSkill);
    return true;
}

bool InputConvertMoba::processMobaWheelKey(const QKeyEvent *from)
{
    if (tryCancelMobaSkillByKey(from)) {
        return true;
    }
    if (m_context.steerWheel().mobaWheel.toggleMode) {
        return m_toggle->onKeyEvent(from);
    }
    return false;
}

bool InputConvertMoba::handleMobaWheelModifierKey(const QKeyEvent *from)
{
    if (from->key() != Qt::Key_Control) {
        return false;
    }
    if (QEvent::KeyPress != from->type() && QEvent::KeyRelease != from->type()) {
        return false;
    }
    if (!m_context.steerWheel().mobaWheel.toggleMode) {
        return false;
    }
    return m_toggle->setKeyLatch(MobaWheelToggleMode::LatchSource::Modifier, QEvent::KeyPress == from->type());
}

void InputConvertMoba::resetToggleState()
{
    if (m_toggle) {
        m_toggle->resetState();
    }
}

bool InputConvertMoba::processMobaAttackMouse(const QMouseEvent *from, const KeyMap::KeyMapNode &node)
{
    // 鼠标普攻键：按下开始连点（或修饰键目标），松开结束
    if (QEvent::MouseButtonPress == from->type() || QEvent::MouseButtonDblClick == from->type()) {
        handleMobaAttackPress(node, from->button(), from->modifiers());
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
        handleMobaAttackPress(node, from->key(), from->modifiers());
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
    const QVector<const KeyMap::KeyMapNode *> attackNodes = m_context.keyMap().nodesOfType(KeyMap::KMT_MOBA_ATTACK);
    for (const KeyMap::KeyMapNode *node : attackNodes) {
        const KeyMap::KeyNode &directionKey = node->data.mobaAttack.directionKey;
        if (directionKey.type != KeyMap::AT_KEY || directionKey.key != from->key()) {
            continue;
        }
        if (QEvent::KeyRelease == from->type()) {
            m_attack.release(from->key());
            if (m_context.steerWheel().mobaWheel.toggleMode) {
                m_toggle->setKeyLatch(MobaWheelToggleMode::LatchSource::DirectionKey, false);
            }
            syncAttackCursorState();
            return true;
        }
        // 方位键按住期间同样锁存轮盘方向，避免拖动普攻时改变移动方向
        if (m_context.steerWheel().mobaWheel.toggleMode) {
            m_toggle->setKeyLatch(MobaWheelToggleMode::LatchSource::DirectionKey, true);
        }
        const auto &attack = node->data.mobaAttack;
        if (m_attack.pressDirection(from->key(), attack.attackPos, attack.skillRatio)) {
            updateMobaAttackDirection(m_context.steerWheel().mobaWheel.localPos);
            qDebug() << "moba attack mode: mouse direction" << "key:" << from->key();
        }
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
    bool handled = false;
    if (from->key() == Qt::Key_Shift) {
        handled = m_attack.setShiftHeld(pressed);
    } else if (from->key() == Qt::Key_Alt) {
        handled = m_attack.setAltHeld(pressed);
    } else {
        return false;
    }
    if (handled) {
        syncAttackCursorState();
    }
    return handled;
}

void InputConvertMoba::handleMobaAttackPress(const KeyMap::KeyMapNode &node, const int key, const Qt::KeyboardModifiers modifiers)
{
    const auto &attack = node.data.mobaAttack;
    AttackGesture::AttackSettings settings;
    settings.attackPos = attack.attackPos;
    settings.minionPos = attack.minionPos;
    settings.towerPos = attack.towerPos;
    settings.rate = attack.rate;
    m_attack.pressAttack(key, settings, modifiers.testFlag(Qt::ShiftModifier), modifiers.testFlag(Qt::AltModifier));
    syncAttackCursorState();
}

void InputConvertMoba::handleMobaAttackRelease(const int key)
{
    m_attack.release(key);
    syncAttackCursorState();
}

void InputConvertMoba::stopMobaAttack()
{
    // 强制结束当前普攻（切换目标、失焦、重载 keymap 时使用），立即抬起触摸
    m_attack.stopAttack();
}

void InputConvertMoba::resetMobaAttackState()
{
    m_attack.resetAttack();
    syncAttackCursorState();
    m_wheelCancelButton = Qt::NoButton;
    m_customTouching = false;
    m_activeSkillPresses.clear();
    if (m_game) {
        m_game->setCtrlCursorActive(false);
    }
}

void InputConvertMoba::syncAttackCursorState()
{
    if (!m_game) {
        return;
    }
    m_game->setAttackCursorActive(m_attack.attackActive());
}

void InputConvertMoba::updateMobaAttackDirection(const QPointF &localPos)
{
    // 与技能瞄准共用 calcPerspectiveSkillDistance：拖动距离随鼠标离角色中心距离缩放，避免固定半径放大
    QPointF centerPos(0.5, 0.5);
    if (m_context.keyMap().mobaWheel()) {
        centerPos = m_context.steerWheel().mobaWheel.characterCenterPos;
    }
    m_attack.moveAttack(localPos, m_context.showSize(), centerPos);
}
