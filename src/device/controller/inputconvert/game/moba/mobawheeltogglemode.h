#ifndef MOBAWHEELTOGGLEMODE_H
#define MOBAWHEELTOGGLEMODE_H

class InputConvertGame;
class QMouseEvent;
class QKeyEvent;
class QPointF;

// MOBA wheel "toggle" mouse control mode:
// - keyNode (default Key_A in toggle mode): click/judged on press idempotently activates wheel
//   and enters pointer-mapped direction without toggling mapping off on repeated presses
// - mouse button release: ignored
// - WASD/keyboard direction keys: disabled in toggle mode (ignored by processSteerWheel)
// - latchKey (default RightButton in toggle mode): latch/unlatch current wheel direction while wheeling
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
    void applyMappedDirection();
    void toggleDirectionLatch();

    InputConvertGame *m_game = nullptr;
    bool m_directionLatched = false;
};

#endif // MOBAWHEELTOGGLEMODE_H
