#ifndef MOBAWHEELTOGGLEMODE_H
#define MOBAWHEELTOGGLEMODE_H

class InputConvertGame;
class QMouseEvent;
class QKeyEvent;

// MOBA wheel "toggle" mouse control mode:
// - click main mouse button: idempotently ensure wheel is active and immediately move toward current mouse bearing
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

    InputConvertGame *m_game = nullptr;
};

#endif // MOBAWHEELTOGGLEMODE_H
