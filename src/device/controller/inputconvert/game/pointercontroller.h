#ifndef POINTERCONTROLLER_H
#define POINTERCONTROLLER_H

#include <functional>

#include "game/gameinputsession.h"
#include "mouse/cursorstate.h"

class KeyMap;
class MouseLookController;
class QKeyEvent;

// 指针模式与光标表现：唯一持有 pointerMode 与 CursorState，
// 负责光标隐藏/恢复、屏幕锁定（ClipCursor）以及切换指针模式时的鼠标归位。
class PointerController
{
public:
    PointerController(GameInputSession &session, MouseLookController &mouseLook);

    bool pointerMode() const { return m_pointerMode; }
    void setPointerMode(bool mode);

    void switchMouse(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void switchMouse(const KeyMap::KeyMapNode &node, bool forceSwitchOn, bool forceSwitchOff);

    void hideMouseCursor(bool hide);
    void setCursorStyle(bool lolCursor);
    void setAttackCursor(bool active);
    void setCtrlCursor(bool active);

    std::function<void(bool)> onMouseCursorHided;
    std::function<void(bool)> onCursorStyleChanged;
    std::function<void(bool)> onAttackCursorChanged;
    std::function<void(bool)> onCtrlCursorChanged;

private:
    GameInputSession &m_session;
    MouseLookController &m_mouseLook;
    bool m_pointerMode = false;
    CursorState m_cursorState;
};

#endif // POINTERCONTROLLER_H
