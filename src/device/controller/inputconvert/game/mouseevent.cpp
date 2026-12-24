// extracted from inputconvertgame.cpp
#include "inputconvertgame.h"
#include <Windows.h>

// 鼠标视角移动的基准分辨率：设备物理分辨率(长边×短边)，连接设备时由 Device 经
// Controller 注入 m_mouseMoveRefSize（未取到时回退 3096x2064，与 keymap 调参基准一致）。
// 用它替代 m_frameSize，使鼠标手感与视频编码分辨率(max_size)彻底解耦：
// 否则 max_size 从 3096 改到 1920 时，视角转动速度会变成 1.61 倍。

bool InputConvertGame::needsRawMouseInput()
{
    // 与 rawMouseEvent 的生效条件保持一致
    return m_gameMap && !m_pointerMode && m_keyMap.mouseMove();
}

void InputConvertGame::rawMouseEvent(const int dx, const int dy, DWORD buttons)
{

    if (!m_gameMap || m_pointerMode || !m_keyMap.mouseMove()) {
        return;
    }

    if (dx == 0 && dy == 0) {
        return;
    }

    mouseMoveStartTouch(QPointF());

    const QPointF speedRatio = m_currentSpeedRatio;

    const qreal refW = m_mouseMoveRefSize.width();
    const qreal refH = m_mouseMoveRefSize.height();
    QPointF currentConvertPos(
        m_ctrlMouseMove.lastConvertPos.x() + dx / (speedRatio.x() * refW),
        m_ctrlMouseMove.lastConvertPos.y() + dy / (speedRatio.y() * refH));

    m_ctrlMouseMove.lastConvertPos = currentConvertPos;
    m_ctrlMouseMove.processedPos = currentConvertPos;
    m_ctrlMouseMove.waitClick = true;
    ensureLoopTimerRunning();

    if (!m_ctrlMouseMove.needResetTouch) {
        if (currentConvertPos.x() <= 0) {
            currentConvertPos.setX(0);
        } else if (currentConvertPos.x() >= 1) {
            currentConvertPos.setX(0.99);
        }
        if (currentConvertPos.y() <= 0) {
            currentConvertPos.setY(0);
        } else if (currentConvertPos.y() >= 1) {
            currentConvertPos.setY(0.99);
        }
        m_ctrlMouseMove.lastConvertPos = currentConvertPos;
        m_ctrlMouseMove.processedPos = currentConvertPos;
        m_ctrlMouseMove.waitClick = true;
        return;
    }

    if (checkBoundary(currentConvertPos)) {

        if (currentConvertPos.x() >= 1) {
            qDebug() << "超出右边界！！！！！！";
            currentConvertPos.setX(0.99);
        } else if (currentConvertPos.x() <= 0) {
            currentConvertPos.setX(0);
        }
        if (currentConvertPos.y() >= 1)
            currentConvertPos.setY(0.99);
        else if (currentConvertPos.y() <= 0)
            currentConvertPos.setY(0);

        mouseMove(currentConvertPos);
        mouseMoveStopTouch(true);
        mouseMoveStartTouch(QPointF());
        m_ctrlMouseMove.waitClick = false;
        startMouseMoveTimer();
        ensureLoopTimerRunning();
        qDebug() << "超出边界，重置坐标";

        const QPointF startPos = m_keyMap.mouseMove()->startPos;
        m_ctrlMouseMove.leftBoundary = generateDouble(qBound(0.1, startPos.x() - 0.3, 0.9), qBound(0.1, startPos.x() - 0.25, 0.9));
        m_ctrlMouseMove.maxBoundary = generateDouble(0.9, 0.95);
        m_ctrlMouseMove.topBoundary = generateDouble(0.05, 0.1);
    }
}

bool InputConvertGame::processMouseMove(const QMouseEvent *from)
{
    if (QEvent::MouseMove != from->type()) {
        return false;
    }
#if defined(Q_OS_WIN32)
    return true;
#endif
    mouseMoveStartTouch(QPointF());

    startMouseMoveTimer();

    bool outOfBoundary = checkCursorPos(from);

    QPointF lastPos = m_ctrlMouseMove.lastPos;

    if (outOfBoundary) {
        lastPos = m_ctrlMouseMove.cursorPos;
        m_ctrlMouseMove.cursorPos = from->localPos();
        //        qDebug()<< "mouse move out of boundary, lastPos:" << lastPos << "cursorPos:" << m_ctrlMouseMove.cursorPos;
    } else {
        m_ctrlMouseMove.lastPos = from->localPos();
    }
    //    qDebug() << "mouse move from:" << from->localPos() << "lastPos:" << lastPos << "outOfBoundary:" << outOfBoundary;
    QPointF speedRatio = m_currentSpeedRatio;
    QPointF distance_raw{ from->localPos() - lastPos };

    if (qAbs(distance_raw.x()) > 200) {
        qDebug() << "mouse move distance_raw:" << distance_raw;
    }

    const qreal refW = m_mouseMoveRefSize.width();
    const qreal refH = m_mouseMoveRefSize.height();
    QPointF currentConvertPos(
        m_ctrlMouseMove.lastConvertPos.x() + distance_raw.x() / (speedRatio.x() * refW),
        m_ctrlMouseMove.lastConvertPos.y() + distance_raw.y() / (speedRatio.y() * refH));

    if (!m_ctrlMouseMove.needResetTouch) {
        bool boundary = false;
        if (currentConvertPos.x() <= 0) {
            currentConvertPos.setX(0);
            boundary = true;
        } else if (currentConvertPos.x() >= 1) {
            currentConvertPos.setX(1);
            boundary = true;
        }
        if (currentConvertPos.y() <= 0) {
            currentConvertPos.setY(0);
            boundary = true;
        } else if (currentConvertPos.y() >= 1) {
            currentConvertPos.setY(1);
            boundary = true;
        }
        if (boundary) {
            mouseMove(currentConvertPos);
            return true;
        }
    }

    if (checkBoundary(currentConvertPos)) {
        //        qDebug() << "over the boundary";
        if (currentConvertPos.x() >= 1)
            currentConvertPos.setX(1);
        else if (currentConvertPos.x() <= 0)
            currentConvertPos.setX(0);
        if (currentConvertPos.y() >= 1)
            currentConvertPos.setY(1);
        else if (currentConvertPos.y() <= 0)
            currentConvertPos.setY(0);

        if (currentConvertPos.x() == 0 || currentConvertPos.x() == 1) {
            qDebug() << "out of pad boundary pos:" << currentConvertPos;
        }
        mouseMove(currentConvertPos);
        mouseMoveStopTouch(true);
        mouseMoveStartTouch(QPointF());
        m_ctrlMouseMove.leftBoundary = generateDouble(0.25, 0.4);
        m_ctrlMouseMove.maxBoundary = generateDouble(0.8, 0.95);
        m_ctrlMouseMove.topBoundary = generateDouble(0.05, 0.2);
        return true;
    }
    mouseMove(currentConvertPos);
    //    qint64 elapsedMs = timer.elapsed(); // 获取毫秒耗时
    //    qDebug() << "mouse move elapsed time:" << elapsedMs << "ms";
    return true;
}
