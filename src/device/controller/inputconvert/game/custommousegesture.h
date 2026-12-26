#ifndef CUSTOMMOUSEGESTURE_H
#define CUSTOMMOUSEGESTURE_H

#include <functional>

#include "game/gameinputsession.h"

class KeyGesture;
class MouseLookController;
class PointerController;
class QMouseEvent;

// 鼠标按键手势：自定义鼠标映射（Ctrl 多击/拖拽、左键拖动、右键返回）、
// 普通按键点击绑定与多击绑定。键位路由入口 processMouseClick 在此完成。
class CustomMouseGesture
{
public:
    CustomMouseGesture(GameInputSession &session,
                       PointerController &pointer,
                       KeyGesture &keys,
                       MouseLookController &mouseLook);

    bool processMouseClick(const QMouseEvent *from);
    bool processCustomMouseClick(const QMouseEvent *from);
    void processBoundMouseClick(const QMouseEvent *from, const KeyMap::KeyMapNode &node);

    std::function<bool(const QMouseEvent *)> mobaWheelHandler;

private:
    GameInputSession &m_session;
    PointerController &m_pointer;
    KeyGesture &m_keys;
    MouseLookController &m_mouseLook;
};

#endif // CUSTOMMOUSEGESTURE_H
