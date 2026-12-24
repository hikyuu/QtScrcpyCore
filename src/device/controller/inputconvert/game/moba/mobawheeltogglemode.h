#ifndef MOBAWHEELTOGGLEMODE_H
#define MOBAWHEELTOGGLEMODE_H

class GameInputContext;
class QPointF;
class QMouseEvent;
class QKeyEvent;

// MOBA wheel "toggle" mouse control mode:
// - keyNode (default RightButton): click/press ensures wheel is active (resetting it first if already active)
//   and enters pointer-mapped direction; repeated presses do not toggle mapping off
// - latchKey (default Key_A): latch current wheel direction while wheeling; pressing again
//   updates the latched mapped point with the current pointer; mouse move no longer changes direction
// - mouse button release: ignored
// - WASD/keyboard direction keys: disabled in toggle mode (ignored by processSteerWheel)
// - releaseKey: release wheel immediately (up touch at current position) and reset state
// - Ctrl key / attack direction key (Space): latch wheel direction while held, restore mouse-mapped direction once all released
class MobaWheelToggleMode
{
public:
    explicit MobaWheelToggleMode(GameInputContext &context);
    ~MobaWheelToggleMode();

    enum class LatchSource
    {
        Modifier,     // Ctrl
        DirectionKey, // 普攻方位键（默认 Space）
    };

    bool onMouseWheel(const QMouseEvent *from);
    bool onMouseMove(const QMouseEvent *from);
    void onMouseMoveInternal();
    bool onKeyEvent(const QKeyEvent *from);

    // 按住时锁存当前轮盘方向，全部松开后恢复跟随指针。
    bool setKeyLatch(LatchSource source, bool pressed);

    void releaseImmediately();
    void resetState();

private:
    void clearDelayQueue();
    void activatePointerMapping(const QPointF &localPos, int touchKey);
    void applyMappedDirection();
    void toggleDirectionLatch();

    GameInputContext &m_context;
    bool m_directionLatched = false;
    bool m_modifierLatchHeld = false;
    bool m_directionKeyLatchHeld = false;
    bool m_keyLatchAcquired = false;
};

#endif // MOBAWHEELTOGGLEMODE_H
