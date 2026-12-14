#ifndef MOBAWHEELTOGGLEMODE_H
#define MOBAWHEELTOGGLEMODE_H

class InputConvertGame;
class QMouseEvent;
class QKeyEvent;

// MOBA wheel "toggle" mouse control mode:
// - click main mouse button: take over wheel if not pressed, otherwise toggle mouse direction mapping
// - mouse button release: ignored
// - keyboard direction key press: stop mouse mapping and smoothly hand over to keyboard direction
// - keyboard direction key release: ignored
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

    void onKeyboardDirectionPressed();
    void releaseImmediately();
    void resetState();

private:
    void clearDelayQueue();

    InputConvertGame *m_game = nullptr;
};

#endif // MOBAWHEELTOGGLEMODE_H
