#include "inputconvertgame.h"

#include <QDebug>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTimer>
#include <QWheelEvent>

#include "controlmsg.h"
#include "controller.h"
#include "inputconvertmoba.h"
#include "game/attackgesture.h"
#include "game/custommousegesture.h"
#include "game/gameloop.h"
#include "game/keygesture.h"
#include "game/mouselookcontroller.h"
#include "game/pointercontroller.h"
#include "game/steerwheelcontroller.h"
#include "game/wheelgesture.h"

ControllerTouchSink::ControllerTouchSink(Controller *controller) : m_controller(controller)
{
}

ControllerTouchSink::~ControllerTouchSink() = default;

void ControllerTouchSink::injectTouch(quint64 id,
                                      AndroidMotioneventAction action,
                                      const QRect &position,
                                      float pressure)
{
    if (!m_controller) {
        qWarning() << "TouchManager: Controller is null";
        return;
    }

    ControlMsg *msg = new ControlMsg(ControlMsg::CMT_INJECT_TOUCH);
    if (!msg) {
        qWarning() << "TouchManager: Failed to create ControlMsg";
        return;
    }

    msg->setInjectTouchMsgData(
        id,
        action,
        static_cast<AndroidMotioneventButtons>(0),
        static_cast<AndroidMotioneventButtons>(0),
        position,
        pressure
    );
    m_controller->postControlMsg(msg);
}

InputConvertGame::InputConvertGame(Controller *controller)
    : InputConvertNormal(controller), m_touchSink(controller)
{
    m_touchManager = new TouchManager(&m_touchSink, this);

    m_loop.reset(new GameLoop(this));
    m_context.bind(&m_keyMap, &m_showSize, m_touchManager, m_loop.get(), this);

    m_session.keyMap = &m_keyMap;
    m_session.showSize = &m_showSize;
    m_session.touchManager = m_touchManager;
    m_session.touchSlots = &m_touchSlots;
    m_session.loop = m_loop.get();
    m_session.receiver = this;
    m_session.pointerMode = false;

    m_mouseLook.reset(new MouseLookController(m_session));
    m_pointer.reset(new PointerController(m_session, *m_mouseLook));
    m_wheel.reset(new WheelGesture(m_session));
    m_attack.reset(new AttackGesture(m_touchManager, [this](int ms, std::function<void()> callback) {
        QTimer::singleShot(ms, this, [callback]() { callback(); });
    }));
    m_steerWheel.reset(new SteerWheelController(m_session, m_context));
    m_keys.reset(new KeyGesture(m_session,
                                m_context,
                                *m_attack,
                                *m_pointer,
                                *m_mouseLook,
                                [this](AndroidKeyeventAction action, AndroidKeycode keyCode) {
                                    sendKeyEvent(action, keyCode);
                                }));
    m_customMouse.reset(new CustomMouseGesture(m_session, *m_pointer, *m_keys, *m_mouseLook));

    // 光标状态变化统一转为门面信号，供 Controller/Device 侧消费
    m_pointer->onMouseCursorHided = [this](bool hide) { emit mouseCursorHided(hide); };
    m_pointer->onCursorStyleChanged = [this](bool lolCursor) { emit mouseCursorStyleChanged(lolCursor); };
    m_pointer->onAttackCursorChanged = [this](bool active) { emit mouseCursorAttackChanged(active); };
    m_pointer->onCtrlCursorChanged = [this](bool active) { emit mouseCursorCtrlChanged(active); };

    // GameInputContext 仍作为 InputConvertMoba 的窄接口，委托目标指向手势模块而非门面
    m_context.setProcessCustomMouseClickHandler([this](const QMouseEvent *from) {
        return m_customMouse->processCustomMouseClick(from);
    });
    m_context.setProcessMouseClickHandler([this](const QMouseEvent *from, const KeyMap::KeyMapNode &node) {
        m_customMouse->processBoundMouseClick(from, node);
    });
    m_context.setDragTimeoutHandler([this]() { m_keys->handleDragTimeout(); });

    m_steerWheel->setStopMobaWheelTimerCallback([this]() {
        if (m_moba) {
            m_moba->onStopMobaWheelTimer();
        }
    });

    m_moba = new InputConvertMoba(this, m_context, *m_attack);

    m_customMouse->mobaWheelHandler = [this](const QMouseEvent *from) {
        return m_moba ? m_moba->processMobaWheel(from) : false;
    };

    // 8ms 循环按需运行；tick 顺序保持：视角移动 → 方向盘 → MOBA
    m_loop->addSource([this]() { m_mouseLook->tick(); },
                      [this]() { return m_mouseLook->hasPendingWork(); });
    m_loop->addSource([this]() { m_steerWheel->tick(); },
                      [this]() { return m_steerWheel->hasPendingWork(); });
    m_loop->addSource([this]() {
        if (m_moba) {
            m_moba->processMobaMouseMoveInternal();
        }
    }, [this]() {
        return m_context.mobaMouseMovePending() || (m_attack && m_attack->pending());
    });
}

InputConvertGame::~InputConvertGame()
{
    stopAllInteractions(false);
    m_loop->stop();
    if (m_context.dragDelay().timer) {
        m_context.dragDelay().timer->stop();
        delete m_context.dragDelay().timer;
        m_context.dragDelay().timer = nullptr;
    }
    delete m_moba;
    m_moba = nullptr;
}

void InputConvertGame::stopAllInteractions(bool restoreCursor)
{
    // Keep this conservative: stop what we already stop today,
    // but centralize it so future refactors are safer.
    m_loop->invalidateEpoch();

    // 1) 视角移动与各模块定时器/交互状态
    m_mouseLook->cancel();

    if (m_moba) {
        m_moba->resetMobaAttackState();
    }
    m_context.steerWheel().mobaWheel.quickCast = false;
    m_context.setMobaMouseMovePending(false);

    m_keys->cancel();
    m_wheel->cancel();

    // 方向盘触摸
    if (m_context.steerWheel().mobaWheel.toggleMode) {
        if (m_moba) {
            m_moba->resetToggleState();
        }
    } else {
        m_steerWheel->cancel();
    }

    // 统一取消连点/暂停令牌/普攻状态：一次调用完成全部停止与清理
    if (m_attack) {
        m_attack->cancelAll();
    }

    // Also stop any wheel-click mapping
    const auto wheelTouch = m_touchManager->handleForKey(QEvent::Wheel);
    if (wheelTouch.valid()) {
        m_touchManager->endActive(wheelTouch);
    }

    // Final safety net: release every touch that is still down so pointer ids
    // can never accumulate up to the 10-point limit.
    m_touchManager->releaseAll();

    // 交互状态清理完毕后，如果已无任何待处理工作则停止 8ms 循环
    m_loop->stopIfIdle();

    if (restoreCursor) {
        m_pointer->hideMouseCursor(false);
    }
}

void InputConvertGame::activated(const bool isActive)
{
    if (m_gameMap) {
        if (!isActive) {
            m_pointer->setPointerMode(true);
            stopAllInteractions(true);
        }
    }
    InputConvertNormal::activated(isActive);
}

void InputConvertGame::prepareToDelete()
{
    stopAllInteractions(true);
    // 切换脚本/销毁旧转换器时清除旧脚本的指针样式，新脚本进入 custom 时会重新同步
    m_pointer->setCursorStyle(false);
    InputConvertNormal::prepareToDelete();
}

void InputConvertGame::mouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize)
{
    updateSize(frameSize, showSize);
    if (m_gameMap) {
        // mouse move
        if (!m_pointer->pointerMode() && m_keyMap.mouseMove()) {
            if (m_mouseLook->processMouseMove(from)) {
                return;
            }
        }

        if (m_keyMap.mobaWheel() || m_keyMap.mobaAttack()) {
            if (m_moba && m_moba->processMobaMouseMove(from)) {
                return;
            }
            if (m_moba && m_moba->processMobaMouseClick(from)) {
                return;
            }
        }

        // mouse click
        if (m_customMouse->processMouseClick(from)) {
            return;
        }
    }

    // 处理开关按键
    const KeyMap::KeyNode switchKey = m_keyMap.switchKey();
    if (switchKey.type != KeyMap::AT_KEY && switchKey.key == from->button()) {
        if (from->type() != QEvent::MouseButtonPress) {
            return;
        }
        if (!switchGameMap()) {
            m_pointer->setPointerMode(false);
        }
        return;
    }

    if (m_customNormalMouseClick) {
        m_customMouse->processCustomMouseClick(from);
    } else {
        InputConvertNormal::mouseEvent(from, frameSize, showSize);
    }
}

void InputConvertGame::wheelEvent(const QWheelEvent *from, const QSize &frameSize, const QSize &showSize)
{
    if (m_gameMap) {
        m_wheel->handleWheel(from, m_pointer->pointerMode());
    } else {
        InputConvertNormal::wheelEvent(from, frameSize, showSize);
    }
}

void InputConvertGame::rawMouseEvent(int dx, int dy, DWORD buttons)
{
    Q_UNUSED(buttons);
    if (!m_gameMap || m_pointer->pointerMode() || !m_keyMap.mouseMove()) {
        return;
    }
    m_mouseLook->rawMouseMove(dx, dy);
}

bool InputConvertGame::needsRawMouseInput()
{
    // 与 rawMouseEvent 的生效条件保持一致
    return m_gameMap && !m_pointer->pointerMode() && m_keyMap.mouseMove();
}

void InputConvertGame::keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize)
{
    if (!from || from->isAutoRepeat()) {
        return;
    }
    if (m_gameMap && m_moba) {
        updateSize(frameSize, showSize);
        // 方位键 → 普攻修饰键 → 轮盘修饰键的顺序敏感处理收进 Moba 的单一入口
        if (m_moba->handleMobaInteractionKey(from)) {
            return;
        }
    }
    if (m_gameMap && QEvent::KeyRelease == from->type() && m_moba) {
        // 技能抬起按按下时记录的绑定键收尾，避免先松修饰键导致 Q 与 Shift+Q 混淆
        if (m_moba->handleMobaSkillRelease(from)) {
            return;
        }
    }
    // 任意键抬起都按基础键清理暂停状态：按下和抬起若被解析为不同节点
    // （如按住 Alt 按下 Q 命中技能加点、松开 Alt 后再松开 Q 命中技能），
    // 或 KeyRelease 丢失时，避免 skillPauseTokens/skillActive 残留导致普攻永久被暂停
    if (m_gameMap && QEvent::KeyRelease == from->type() && m_attack) {
        m_attack->clearSkillInteraction(from->key());
    }
    // 快速施法组合键优先于普通按键回退：精确匹配修饰掩码
    const KeyMap::KeyMapNode *quickCastNode = nullptr;
    if (m_gameMap) {
        quickCastNode = m_keyMap.quickCastNodeForKey(from->key(), from->modifiers());
    }
    const KeyMap::KeyMapNode &node = quickCastNode ? *quickCastNode : getNode(from);

    // 处理开关按键
    if (m_keyMap.switchKey().type == KeyMap::AT_KEY && m_keyMap.switchKey().key == from->key()) {
        if (QEvent::KeyPress != from->type()) {
            return;
        }
        if (!switchGameMap()) {
            m_pointer->setPointerMode(false);
            m_mouseLook->setMousePos(node);
        }
        return;
    }

    // 处理特殊按键：可以释放出鼠标的按键
    if (m_gameMap && node.switchMap) {
        updateSize(frameSize, showSize);
        m_pointer->switchMouse(node, from);
    }

    if (m_gameMap) {
        updateSize(frameSize, showSize);
        processType(node, from, quickCastNode != nullptr);
    } else {
        InputConvertNormal::keyEvent(from, frameSize, showSize);
    }
}

void InputConvertGame::processType(const KeyMap::KeyMapNode &node, const QKeyEvent *from, bool quickCastBinding)
{
    switch (node.type) {
    // 处理方向盘
    case KeyMap::KMT_STEER_WHEEL:
        m_steerWheel->processSteerWheel(node, from);
        break;
    // 处理普通按键
    case KeyMap::KMT_CLICK:
        m_keys->processKeyClick(false, node, from);
        m_keys->processAndroidKey(node.data.click.keyNode.androidKey, from->type());
        break;
    case KeyMap::KMT_CLICK_TWICE:
        m_keys->processKeyClick(true, node, from);
        m_keys->processAndroidKey(node.data.clickTwice.keyNode.androidKey, from->type());
        break;
    case KeyMap::KMT_CLICK_MULTI:
        m_keys->processKeyClickMulti(
            node.data.clickMulti.keyNode.delayClickNodes, node.data.clickMulti.keyNode.delayClickNodesCount, node.data.clickMulti.pressTime, from);
        break;
    case KeyMap::KMT_DRAG:
        m_keys->processKeyDrag(node.data.drag.keyNode.pos, node.data.drag.keyNode.extendPos, from);
        break;
    case KeyMap::KMT_ANDROID_KEY:
        m_keys->processAndroidKey(node.data.androidKey.keyNode.androidKey, from->type());
        break;
    case KeyMap::KMT_ROTARY_TABLE:
        m_keys->processRotaryTable(node, from);
        break;
    case KeyMap::KMT_DUAL_MODE:
        processDualMode(node, from);
        break;
    case KeyMap::KMT_PRESS_RELEASE:
        m_keys->processPressRelease(node, from);
        break;
    case KeyMap::KMT_MOBA_SKILL:
        if (m_moba) {
            m_moba->processMobaSkill(node, from, quickCastBinding);
        }
        break;
    case KeyMap::KMT_MOBA_WHEEL:
        if (m_moba) {
            m_moba->processMobaWheelKey(from);
        }
        break;
    case KeyMap::KMT_BURST_CLICK:
        processKeyBoardBurstClick(node, from);
        break;
    case KeyMap::KMT_MOBA_ATTACK:
        if (m_moba) {
            m_moba->processMobaAttackKey(node, from);
        }
        break;
    default:
        //        qDebug() << "Invalid key map type";
        break;
    }
    bool freshMouseMove = node.freshMouseMove;
    if (freshMouseMove) {
        m_mouseLook->stopLookMove();
    }
}

void InputConvertGame::processDualMode(const KeyMap::KeyMapNode &node, const QKeyEvent *from)
{
    KeyMap::KeyMapNode local = node;
    if (m_pointer->pointerMode()) {
        local.type = node.data.dualMode.mouseType;
    } else {
        local.type = node.data.dualMode.accurateType;
    }
    processType(local, from);
}

void InputConvertGame::processKeyBoardBurstClick(const KeyMap::KeyMapNode &node, const QKeyEvent *from)
{
    bool press = false;
    if (QEvent::KeyPress == from->type()) {
        press = true;
    } else if (QEvent::KeyRelease == from->type()) {
        press = false;
    } else {
        return;
    }
    if (!m_attack) {
        return;
    }
    if (press) {
        m_attack->startBurst(from->key(), node.data.burstClick.keyNode.pos, node.data.burstClick.rate);
    } else {
        m_attack->stopBurst(from->key());
    }
}

bool InputConvertGame::isCurrentCustomKeymap()
{
    return m_gameMap;
}

const KeyMap *InputConvertGame::keyMap() const
{
    return &m_keyMap;
}

void InputConvertGame::loadKeyMap(const QString &json)
{
    const KeyMap::ParseResult parsed = KeyMap::parse(json);
    if (!parsed.ok) {
        // 结构错误整份拒绝：保留旧 keymap 与当前交互状态
        qWarning().noquote() << "keymap load failed:" << parsed.error;
        return;
    }
    const bool wasToggleMode = m_context.steerWheel().mobaWheel.toggleMode;
    if (m_moba) {
        m_moba->resetMobaAttackState();
    }
    m_keyMap = parsed.keyMap;
    bool newToggleMode = false;
    if (const KeyMap::MouseMoveSettings *mouseMove = m_keyMap.mouseMove()) {
        m_mouseLook->setDefaultSpeedRatio(mouseMove->speedRatio);
        m_customNormalMouseClick = m_keyMap.customMouseClick();
        if (const KeyMap::SteerWheelSettings *steerWheel = m_keyMap.steerWheel()) {
            m_context.steerWheel().simulateWheel = steerWheel->simulateWheel;
            m_context.steerWheel().keepMove = steerWheel->keepMove;
            m_context.steerWheel().fixedStick = steerWheel->fixedStick;
        }
    }
    if (const KeyMap::MobaWheelSettings *mobaWheel = m_keyMap.mobaWheel()) {
        if (const KeyMap::SteerWheelSettings *steerWheel = m_keyMap.steerWheel()) {
            m_context.steerWheel().simulateWheel = steerWheel->simulateWheel;
            m_context.steerWheel().scaleRatio = steerWheel->scaleRatio;
            m_context.steerWheel().keepMove = steerWheel->keepMove;
        }
        m_context.steerWheel().mobaWheel.skillOffset = mobaWheel->skillOffset;
        m_context.steerWheel().mobaWheel.characterCenterPos = mobaWheel->centerPos;
        m_context.steerWheel().mobaWheel.wheelCenterPos = mobaWheel->wheelPos;
        m_context.steerWheel().mobaWheel.speedRatio = mobaWheel->speedRatio;

        qDebug() << "loadKeyMap scaleRatio:" << m_context.steerWheel().scaleRatio;
        qDebug() << "steerWheel simulateWheel:" << m_context.steerWheel().simulateWheel;

        newToggleMode = (mobaWheel->mouseMode == KeyMap::MobaWheelMouseMode::Toggle);
    }
    m_context.steerWheel().mobaWheel.toggleMode = newToggleMode;
    if ((wasToggleMode || newToggleMode) && m_moba) {
        m_moba->resetToggleState();
    }
    // keymap 变更可能改变 simulateWheel/keepMove/toggleMode 等判定条件，必要时恢复循环
    if (m_loop && m_loop->hasPendingWork()) {
        m_loop->ensureRunning();
    }
}

void InputConvertGame::setGameMapEnabled(bool enabled)
{
    if (m_gameMap == enabled) {
        return;
    }
    switchGameMap();
}

void InputConvertGame::setAttackCursorActive(bool active)
{
    m_pointer->setAttackCursor(active);
}

void InputConvertGame::setCtrlCursorActive(bool active)
{
    m_pointer->setCtrlCursor(active);
}

void InputConvertGame::setMouseMoveRefSize(const QSize &size)
{
    m_mouseLook->setMouseMoveRefSize(size);
}

void InputConvertGame::updateSize(const QSize &frameSize, const QSize &showSize)
{
    if (showSize != m_showSize) {
        if (m_gameMap && m_keyMap.mouseMove()) {
#ifdef QT_NO_DEBUG
            // show size change, resize grab cursor
            emit grabCursor(true);
#endif
        }
        m_frameSize = frameSize;
        m_showSize = showSize;
        m_touchManager->updateSize(frameSize);
        m_mouseLook->setShowSize(showSize);
        qDebug() << "updateSize frameSize:" << m_frameSize << "showSize:" << m_showSize;
    }
}

void InputConvertGame::sendKeyEvent(AndroidKeyeventAction action, AndroidKeycode keyCode)
{
    auto *controlMsg = new ControlMsg(ControlMsg::CMT_INJECT_KEYCODE);
    if (!controlMsg) {
        return;
    }

    controlMsg->setInjectKeycodeMsgData(action, keyCode, 0, AMETA_NONE);
    sendControlMsg(controlMsg);
}

bool InputConvertGame::switchGameMap()
{
    InputConvertNormal::prepareToDelete();
    m_gameMap = !m_gameMap;
    qInfo() << QString("current keymap mode: %1").arg(m_gameMap ? "custom" : "normal");
    if (!m_gameMap) {
        // 切回正常映射时，先抬起所有自定义映射产生的触摸并停止其定时器/状态
        stopAllInteractions(false);
    }
    // 指针样式由 custom 模式与脚本声明决定，与是否隐藏 PC 指针解耦：
    // MOBA 脚本没有 mouseMoveMap，不隐藏 PC 指针但也需要同步 LOL 指针样式
    const bool lolCursor = m_gameMap && m_keyMap.cursorStyle() == QLatin1String("lol");
    m_pointer->setCursorStyle(lolCursor);
    if (!m_keyMap.mouseMove()) {
        return m_gameMap;
    }
#ifdef QT_NO_DEBUG
    // grab cursor and set cursor only mouse move map
    emit grabCursor(m_gameMap);
#endif
    m_pointer->hideMouseCursor(m_gameMap);

    if (m_gameMap) {
        m_mouseLook->captureCursorAsLastPos();
    }
    return m_gameMap;
}

const KeyMap::KeyMapNode &InputConvertGame::getNode(const QKeyEvent *from)
{
    static const KeyMap::KeyMapNode invalidNode;
    const KeyMap::KeyMapNode *node = m_keyMap.bindingForKey(from->key(), from->modifiers());
    return node ? *node : invalidNode;
}
