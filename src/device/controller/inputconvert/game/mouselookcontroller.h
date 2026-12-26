#ifndef MOUSELOOKCONTROLLER_H
#define MOUSELOOKCONTROLLER_H

#include <QPoint>
#include <QPointF>
#include <QSize>
#include <QTimer>

#include "game/gameinputsession.h"
#include "touchmanager.h"

class QMouseEvent;

// 鼠标视角移动模块：拥有原始鼠标/鼠标移动的位移状态、准心边界、重置触摸定时器与基准分辨率。
// 是否启用由门面按 gameMap/pointerMode/keymap 判定后调用，模块内部不再反向依赖门面。
class MouseLookController
{
public:
    explicit MouseLookController(GameInputSession &session);

    void setMouseMoveRefSize(const QSize &size);
    void setDefaultSpeedRatio(const QPointF &ratio);
    void setTemporarySpeedRatio(const QPointF &ratio);
    void restoreDefaultSpeedRatio();
    void setShowSize(const QSize &showSize);
    QSize mouseMoveRefSize() const { return m_mouseMoveRefSize; }

    void rawMouseMove(int dx, int dy);
    bool processMouseMove(const QMouseEvent *from);

    void tick();
    bool hasPendingWork() const;

    void cancel();
    void stopLookMove();

    // 旋盘等外部手势接管/归还视角触摸（隐藏视角移动时使用）
    void takeOverTouch(TouchManager::TouchHandle h, const QPointF &pos);
    QPointF releaseTakeOverTouch(TouchManager::TouchHandle h, const QPointF &fallbackPos);

    void setMousePos(const KeyMap::KeyMapNode &node);
    void captureCursorAsLastPos();

private:
    struct MouseMoveState
    {
        int dx = 0;
        int dy = 0;
        QPointF startPos;
        QPointF lastConvertPos;
        QPointF processedPos;
        bool waitClick = false;
        QPointF cursorPos;
        QPoint centerPos;
        bool outOfBoundary = false;
        QPointF lastPos = { 0.0, 0.0 };
        TouchManager::TouchHandle focusTouch;
        bool touching = false;
        double leftBoundary = 0.3;
        double topBoundary = 0.1;
        double maxBoundary = 0.9;
        int resetMoveDelay = 100;
        bool needResetTouch = true;
    };

    bool mouseMoveStartTouch(const QPointF &pos);
    void mouseMoveStopTouch(bool delay);
    void startMouseMoveTimer();
    void stopMouseMoveTimer();
    void onResetMoveTimer();
    bool mouseMoveTo(const QPointF &currentConvertPos);
    bool checkBoundary(const QPointF &currentConvertPos) const;
    bool checkCursorPos(const QMouseEvent *from);
    bool checkOutOfBoundary(const QPoint &pos, int oneOfSevenWidth, int oneOfSevenHeight) const;
    static void moveCursorTo(const QMouseEvent *from, const QPoint &localPosPixel);

    GameInputSession &m_session;
    MouseMoveState m_ctrlMouseMove;
    QSize m_mouseMoveRefSize = QSize(3096, 2064);
    QPointF m_currentSpeedRatio;
    QPointF m_defaultSpeedRatio;
    QTimer m_resetMoveTimer;
};

#endif // MOUSELOOKCONTROLLER_H
