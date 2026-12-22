#ifndef MOBAWHEELTOGGLEMODE_H
#define MOBAWHEELTOGGLEMODE_H

class InputConvertGame;
class QPointF;
class QMouseEvent;
class QKeyEvent;

// MOBA wheel "toggle" mouse control mode:
// - keyNode (default RightButton): click/press ensures wheel is active (resetting it first if already active)
//   and enters pointer-mapped direction; repeated presses do not toggle mapping off
// - latchKey (default Key_A): latch/unlatch current wheel direction while wheeling; mouse move no longer changes direction
// - mouse button release: ignored
// - WASD/keyboard direction keys: disabled in toggle mode (ignored by processSteerWheel)
// - releaseKey: release wheel immediately (up touch at current position) and reset state
class MobaWheelToggleMode
{
public:
    explicit MobaWheelToggleMode(InputConvertGame *game);
    ~MobaWheelToggleMode();

    bool onMouseWheel(const QMouseEvent *from);
    bool onMouseMove(const QMouseEvent *from);
    void onMouseMoveInternal();
    bool onKeyEvent(const QKeyEvent *from);

    void releaseImmediately();
    void resetState();

private:
    void clearDelayQueue();
    void activatePointerMapping(const QPointF &localPos, int touchKey);
    void toggleDirectionLatch();

    InputConvertGame *m_game = nullptr;
    bool m_directionLatched = false;
};

#endif // MOBAWHEELTOGGLEMODE_H
