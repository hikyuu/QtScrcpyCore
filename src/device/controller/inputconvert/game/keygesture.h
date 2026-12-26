#ifndef KEYGESTURE_H
#define KEYGESTURE_H

#include <functional>

#include <QEvent>
#include <QPointF>

#include "game/gameinputsession.h"

class AttackGesture;
class GameInputContext;
class KeyMap;
class MouseLookController;
class PointerController;
class QKeyEvent;
class QTimer;

// 键盘/按键手势模块：单击/双击/连点时序、长按、拖拽延迟队列、旋盘及 Android 按键透传。
// 拖拽队列状态仍由 GameInputContext 与 MOBA 技能施法共享，本模块负责其定时推进与收尾。
class KeyGesture
{
public:
    using SendKeyCallback = std::function<void(AndroidKeyeventAction, AndroidKeycode)>;

    KeyGesture(GameInputSession &session,
               GameInputContext &context,
               AttackGesture &attack,
               PointerController &pointer,
               MouseLookController &mouseLook,
               SendKeyCallback sendKey);

    void processKeyClick(bool clickTwice, const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void processKeyClickMulti(const KeyMap::DelayClickNode *nodes, int count, double pressTime, const QKeyEvent *from);
    void processKeyDrag(const QPointF &startPos, QPointF endPos, const QKeyEvent *from);
    void processPressRelease(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void processRotaryTable(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void processAndroidKey(AndroidKeycode androidKey, QEvent::Type type);

    // 自定义鼠标（Ctrl+右键）复用的拖拽队列入口
    void startCustomDrag(int key, const QPointF &startPos, const QPointF &endPos, int stepCount);

    void handleDragTimeout();
    void dragStop();
    bool dragTimerActive() const;
    void cancel();

private:
    QTimer *ensureDragDelayTimer();
    void clearDragDelayTimer();

    GameInputSession &m_session;
    GameInputContext &m_context;
    AttackGesture &m_attack;
    PointerController &m_pointer;
    MouseLookController &m_mouseLook;
    SendKeyCallback m_sendKey;
};

#endif // KEYGESTURE_H
