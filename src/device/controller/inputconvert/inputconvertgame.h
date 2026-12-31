#ifndef INPUTCONVERTGAME_H
#define INPUTCONVERTGAME_H

#include <QPointF>
#include <QSize>

#include <memory>

#include "inputconvertnormal.h"
#include "keymap.h"
#include "touchmanager.h"
#include "game/gameinputcontext.h"
#include "game/gameinputsession.h"
#include "game/touchslots.h"

class Controller;
class InputConvertMoba;
class AttackGesture;
class GameLoop;
class MouseLookController;
class PointerController;
class WheelGesture;
class KeyGesture;
class CustomMouseGesture;
class SteerWheelController;

// 生产环境的 TouchSink：把 TouchManager 的语义事件编码为 ControlMsg 并投递到 Controller。
class ControllerTouchSink : public TouchSink
{
public:
    explicit ControllerTouchSink(Controller *controller);
    ~ControllerTouchSink() override;

    void injectTouch(quint64 id,
                     AndroidMotioneventAction action,
                     const QRect &position,
                     float pressure) override;

private:
    QPointer<Controller> m_controller;
};

// 游戏输入门面：只负责事件入口、KMT 路由、键位脚本装载与模块装配/生命周期；
// 具体手势行为分别由 game/ 下的交互模块承担。
class InputConvertGame : public InputConvertNormal
{
    Q_OBJECT
public:
    InputConvertGame(Controller *controller);

    ~InputConvertGame() override;

    void mouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize) override;

    void wheelEvent(const QWheelEvent *from, const QSize &frameSize, const QSize &showSize) override;

    void rawMouseEvent(int dx, int dy, DWORD buttons) override;

    void keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize) override;

    bool isCurrentCustomKeymap() override;

    const KeyMap *keyMap() const override;

    // 与 rawMouseEvent 的生效条件保持一致：仅在自定义键位、非准心模式且有鼠标移动映射时
    // 才需要系统级原始鼠标输入
    bool needsRawMouseInput() override;

    void loadKeyMap(const QString &json);

    void setMouseMoveRefSize(const QSize &size) override;

    void setGameMapEnabled(bool enabled) override;

    // 普通攻击状态变化时由 InputConvertMoba 通知，用于切换手机端指针样式
    void setAttackCursorActive(bool active);

    // MOBA 中 Ctrl 按下/松开时由 InputConvertMoba 通知，用于切换 Ctrl 指针样式
    void setCtrlCursorActive(bool active);

signals:

    void mouseCursorHided(bool hide);
    void mouseCursorStyleChanged(bool lolCursor);
    void mouseCursorAttackChanged(bool active);
    void mouseCursorCtrlChanged(bool active);

protected:
    void updateSize(const QSize &frameSize, const QSize &showSize);

    void sendKeyEvent(AndroidKeyeventAction action, AndroidKeycode keyCode);

    void activated(bool isActive) override;

    void prepareToDelete() override;

private:
    void stopAllInteractions(bool restoreCursor);

    bool switchGameMap();

    void processType(const KeyMap::KeyMapNode &node, const QKeyEvent *from, bool quickCastBinding = false);
    void processDualMode(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void processKeyBoardBurstClick(const KeyMap::KeyMapNode &node, const QKeyEvent *from);

    const KeyMap::KeyMapNode &getNode(const QKeyEvent *from);

    QSize m_frameSize;
    QSize m_showSize;
    bool m_gameMap = false;
    bool m_customNormalMouseClick = false;
    KeyMap m_keyMap;

    ControllerTouchSink m_touchSink;
    TouchManager *m_touchManager = nullptr;
    TouchSlots m_touchSlots;

    // 与 MOBA 共享的交互状态（方向盘/技能拖拽/mouse move pending）及窄接口
    GameInputContext m_context;
    GameInputSession m_session;

    std::unique_ptr<GameLoop> m_loop;
    std::unique_ptr<MouseLookController> m_mouseLook;
    std::unique_ptr<PointerController> m_pointer;
    std::unique_ptr<WheelGesture> m_wheel;
    std::unique_ptr<KeyGesture> m_keys;
    std::unique_ptr<CustomMouseGesture> m_customMouse;
    std::unique_ptr<SteerWheelController> m_steerWheel;
    std::unique_ptr<AttackGesture> m_attack;

    // MOBA helper module
    InputConvertMoba *m_moba = nullptr;
};

#endif // INPUTCONVERTGAME_H
