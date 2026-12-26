#include "mouselookcontroller.h"

#include <QApplication>
#include <QCursor>
#include <QDebug>
#include <QMouseEvent>
#include <QRandomGenerator>
#include <QWidget>

#include "inputconvertgame_utils.h"
#include "gameloop.h"

// 鼠标视角移动的基准分辨率：设备物理分辨率(长边×短边)，连接设备时由 Device 经
// Controller 注入，未取到时回退 3096x2064（与 keymap 调参基准一致）。
// 用它替代视频帧尺寸，使鼠标手感与视频编码分辨率(max_size)解耦。

MouseLookController::MouseLookController(GameInputSession &session)
    : m_session(session)
{
    m_resetMoveTimer.setSingleShot(true);
    QObject::connect(&m_resetMoveTimer, &QTimer::timeout, &m_resetMoveTimer, [this]() { onResetMoveTimer(); });
}

void MouseLookController::setMouseMoveRefSize(const QSize &size)
{
    if (size.width() <= 0 || size.height() <= 0) {
        return;
    }
    // 规范化成"长边×短边"，这样手机横竖屏切换时基准保持一致
    m_mouseMoveRefSize = QSize(qMax(size.width(), size.height()),
                               qMin(size.width(), size.height()));
    qInfo() << "mouse move reference size (device physical):" << m_mouseMoveRefSize;
}

void MouseLookController::setDefaultSpeedRatio(const QPointF &ratio)
{
    m_defaultSpeedRatio = ratio;
    m_currentSpeedRatio = ratio;
}

void MouseLookController::setTemporarySpeedRatio(const QPointF &ratio)
{
    m_currentSpeedRatio = ratio;
}

void MouseLookController::restoreDefaultSpeedRatio()
{
    m_currentSpeedRatio = m_defaultSpeedRatio;
}

void MouseLookController::setShowSize(const QSize &showSize)
{
    m_ctrlMouseMove.centerPos = QPoint(showSize.width() / 2, showSize.height() / 2);
}

void MouseLookController::rawMouseMove(int dx, int dy)
{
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
    if (m_session.loop) {
        m_session.loop->ensureRunning();
    }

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

        mouseMoveTo(currentConvertPos);
        mouseMoveStopTouch(true);
        mouseMoveStartTouch(QPointF());
        m_ctrlMouseMove.waitClick = false;
        startMouseMoveTimer();
        if (m_session.loop) {
            m_session.loop->ensureRunning();
        }
        qDebug() << "超出边界，重置坐标";

        const QPointF startPos = m_session.keyMap->mouseMove()->startPos;
        m_ctrlMouseMove.leftBoundary = generateDouble(qBound(0.1, startPos.x() - 0.3, 0.9), qBound(0.1, startPos.x() - 0.25, 0.9));
        m_ctrlMouseMove.maxBoundary = generateDouble(0.9, 0.95);
        m_ctrlMouseMove.topBoundary = generateDouble(0.05, 0.1);
    }
}

bool MouseLookController::processMouseMove(const QMouseEvent *from)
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
    } else {
        m_ctrlMouseMove.lastPos = from->localPos();
    }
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
            mouseMoveTo(currentConvertPos);
            return true;
        }
    }

    if (checkBoundary(currentConvertPos)) {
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
        mouseMoveTo(currentConvertPos);
        mouseMoveStopTouch(true);
        mouseMoveStartTouch(QPointF());
        m_ctrlMouseMove.leftBoundary = generateDouble(0.25, 0.4);
        m_ctrlMouseMove.maxBoundary = generateDouble(0.8, 0.95);
        m_ctrlMouseMove.topBoundary = generateDouble(0.05, 0.2);
        return true;
    }
    mouseMoveTo(currentConvertPos);
    return true;
}

void MouseLookController::tick()
{
    if (!m_ctrlMouseMove.waitClick) {
        return;
    }
    if (m_ctrlMouseMove.lastConvertPos != m_ctrlMouseMove.processedPos) {
        return;
    }
    startMouseMoveTimer();
    mouseMoveTo(m_ctrlMouseMove.processedPos);
    m_ctrlMouseMove.waitClick = false;
}

bool MouseLookController::hasPendingWork() const
{
    return m_ctrlMouseMove.waitClick;
}

void MouseLookController::cancel()
{
    stopMouseMoveTimer();
    if (m_ctrlMouseMove.touching) {
        m_ctrlMouseMove.touching = false;
        m_session.touchManager->end(m_session.touchManager->handleForKey(Qt::ExtraButton24), m_ctrlMouseMove.lastConvertPos);
    }
}

void MouseLookController::stopLookMove()
{
    stopMouseMoveTimer();
    mouseMoveStopTouch(false);
}

void MouseLookController::takeOverTouch(TouchManager::TouchHandle h, const QPointF &pos)
{
    mouseMoveStopTouch(true);
    m_ctrlMouseMove.touching = true;
    m_ctrlMouseMove.focusTouch = h;
    m_ctrlMouseMove.startPos = pos;
    m_ctrlMouseMove.lastConvertPos = pos;
}

QPointF MouseLookController::releaseTakeOverTouch(TouchManager::TouchHandle h, const QPointF &fallbackPos)
{
    stopMouseMoveTimer();
    m_ctrlMouseMove.needResetTouch = true;
    restoreDefaultSpeedRatio();
    QPointF touchUpPos;
    if (m_ctrlMouseMove.focusTouch.id == h.id) {
        touchUpPos = m_ctrlMouseMove.lastConvertPos;
        m_ctrlMouseMove.touching = false;
    } else {
        touchUpPos = fallbackPos;
    }
    return touchUpPos;
}

bool MouseLookController::mouseMoveTo(const QPointF &currentConvertPos)
{
    if (m_ctrlMouseMove.touching) {
        m_ctrlMouseMove.lastConvertPos = currentConvertPos;
        m_session.touchManager->move(m_ctrlMouseMove.focusTouch, currentConvertPos);
    }
    return true;
}

bool MouseLookController::checkBoundary(const QPointF &currentConvertPos) const
{
    if (!m_ctrlMouseMove.needResetTouch) {
        return false;
    }
    return currentConvertPos.x() > m_ctrlMouseMove.maxBoundary || currentConvertPos.x() < m_ctrlMouseMove.leftBoundary
           || currentConvertPos.y() < m_ctrlMouseMove.topBoundary || currentConvertPos.y() > m_ctrlMouseMove.maxBoundary;
}

bool MouseLookController::checkCursorPos(const QMouseEvent *from)
{
    QPoint pos = from->pos();

    int oneOfSevenWidth = m_ctrlMouseMove.centerPos.x() / 7;
    int oneOfSevenHeight = m_ctrlMouseMove.centerPos.y() / 7;

    bool outOfCenter = false;
    if (pos.x() > m_ctrlMouseMove.centerPos.x() + oneOfSevenWidth) {
        outOfCenter = true;
    } else if (pos.x() < m_ctrlMouseMove.centerPos.x() - oneOfSevenWidth) {
        outOfCenter = true;
    } else if (pos.y() > m_ctrlMouseMove.centerPos.y() + oneOfSevenHeight) {
        outOfCenter = true;
    } else if (pos.y() < m_ctrlMouseMove.centerPos.y() - oneOfSevenHeight) {
        outOfCenter = true;
    }

    if (!outOfCenter) {
        return false;
    }

    bool outOfBoundary = checkOutOfBoundary(pos, oneOfSevenWidth, oneOfSevenHeight);

    if (!outOfBoundary) {
        m_ctrlMouseMove.outOfBoundary = false;
        return outOfBoundary;
    }
    if (!m_ctrlMouseMove.outOfBoundary) {
        m_ctrlMouseMove.cursorPos = m_ctrlMouseMove.lastPos;
        moveCursorTo(from, m_ctrlMouseMove.centerPos);
        m_ctrlMouseMove.lastPos = m_ctrlMouseMove.centerPos;
        m_ctrlMouseMove.outOfBoundary = true;
        return outOfBoundary;
    }
    QWidget *activeWindow = QApplication::activeWindow();
    if (!activeWindow) {
        return outOfBoundary;
    }
    QPoint windowPos = activeWindow->mapFromGlobal(QCursor::pos()); // 转换为当前窗口坐标
    bool current = checkOutOfBoundary(windowPos, oneOfSevenWidth, oneOfSevenHeight);
    if (current) {
        qDebug() << "mouse move still out of boundary pos:" << pos;
        moveCursorTo(from, m_ctrlMouseMove.centerPos);
        return outOfBoundary;
    }

    if (pos.x() == 0 || pos.x() == m_session.showSize->width() - 1 || pos.y() == 0 || pos.y() == m_session.showSize->height() - 1) {
        qDebug() << "mouse move out of edge pos:" << pos;
        m_ctrlMouseMove.outOfBoundary = true;
        moveCursorTo(from, m_ctrlMouseMove.centerPos);
        m_ctrlMouseMove.lastPos = m_ctrlMouseMove.centerPos;
        return outOfBoundary;
    }
    return outOfBoundary;
}

bool MouseLookController::checkOutOfBoundary(const QPoint &pos, int oneOfSevenWidth, int oneOfSevenHeight) const
{
    bool outOfBoundary = false;
    if (pos.x() < oneOfSevenWidth * 2) {
        outOfBoundary = true;
    } else if (pos.x() > m_session.showSize->width() - oneOfSevenWidth * 2) {
        outOfBoundary = true;
    } else if (pos.y() < oneOfSevenHeight * 2) {
        outOfBoundary = true;
    } else if (pos.y() > m_session.showSize->height() - oneOfSevenHeight * 2) {
        outOfBoundary = true;
    }
    return outOfBoundary;
}

void MouseLookController::moveCursorTo(const QMouseEvent *from, const QPoint &localPosPixel)
{
    QPoint posOffset = from->pos() - localPosPixel;
    QPoint globalPos = from->globalPos();
    globalPos -= posOffset;
    QCursor::setPos(globalPos);
}

bool MouseLookController::mouseMoveStartTouch(const QPointF &pos)
{
    const KeyMap::MouseMoveSettings *mouseMove = m_session.keyMap ? m_session.keyMap->mouseMove() : nullptr;
    if (!mouseMove) {
        return false;
    }
    if (!m_ctrlMouseMove.touching && !m_session.pointerMode) {
        QPointF mouseMoveStartPos;
        if (pos.isNull()) {
            mouseMoveStartPos = generatePos(mouseMove->startPos, 0.025);
        } else {
            mouseMoveStartPos = pos;
        }
        const auto h = m_session.touchManager->begin(Qt::ExtraButton24, mouseMoveStartPos);
        if (!h.valid()) {
            return false;
        }
        m_ctrlMouseMove.touching = true;
        m_ctrlMouseMove.focusTouch = h;
        m_ctrlMouseMove.startPos = mouseMoveStartPos;
        m_ctrlMouseMove.lastConvertPos = mouseMoveStartPos;
        return true;
    }
    return false;
}

void MouseLookController::mouseMoveStopTouch(bool delay)
{
    if (!m_ctrlMouseMove.touching) {
        qDebug() << "mouse move stop concurrent: no touching";
        return;
    }
    const auto h = m_session.touchManager->handleForKey(Qt::ExtraButton24);
    if (!h.valid()) {
        m_ctrlMouseMove.touching = false;
        return;
    }

    m_ctrlMouseMove.touching = false;
    QPointF touchUpPos = m_ctrlMouseMove.lastConvertPos;
    if (delay) {
        QTimer::singleShot(QRandomGenerator::global()->bounded(50, 100), m_session.receiver, [this, h, touchUpPos]() {
            if (!m_session.touchManager->isActive(h)) {
                return;
            }
            m_session.touchManager->end(h, touchUpPos);
        });
    } else {
        m_session.touchManager->end(h, touchUpPos);
    }
}

void MouseLookController::startMouseMoveTimer()
{
    m_resetMoveTimer.start(m_ctrlMouseMove.resetMoveDelay);
}

void MouseLookController::stopMouseMoveTimer()
{
    if (m_resetMoveTimer.isActive()) {
        m_resetMoveTimer.stop();
    }
}

void MouseLookController::onResetMoveTimer()
{
    m_resetMoveTimer.stop();
    mouseMoveStopTouch(false);

    if (!m_ctrlMouseMove.needResetTouch || m_session.pointerMode) {
        return;
    }

    if (m_ctrlMouseMove.startPos == m_ctrlMouseMove.lastConvertPos) {
        return;
    }

    const quint64 epoch = m_session.loop ? m_session.loop->epoch() : 0;
    QTimer::singleShot(QRandomGenerator::global()->bounded(50, 100), m_session.receiver, [this, epoch]() {
        if (!m_session.loop || epoch != m_session.loop->epoch()) {
            return;
        }
        mouseMoveStartTouch(QPointF());
    });

    m_ctrlMouseMove.resetMoveDelay = QRandomGenerator::global()->bounded(500, 1000);
}

void MouseLookController::setMousePos(const KeyMap::KeyMapNode &node)
{
    stopMouseMoveTimer();
    mouseMoveStopTouch(false);
    if (m_session.pointerMode) {
        QWidget *activeWindow = QApplication::activeWindow();

        if (node.focusOn) {
            QPoint point = { static_cast<int>(m_session.showSize->width() * node.focusPos.x()), static_cast<int>(m_session.showSize->height() * node.focusPos.y()) };
            if (activeWindow && activeWindow->isFullScreen()) {
                QCursor::setPos(point);
            } else if (activeWindow) {
                QCursor::setPos(activeWindow->mapToGlobal(point));
            } else {
                QCursor::setPos(point);
            }
        } else {
            if (activeWindow && activeWindow->isFullScreen()) {
                QCursor::setPos(m_session.showSize->width() / 2, m_session.showSize->height() / 2);
            } else if (activeWindow) {
                QPoint center = activeWindow->mapToGlobal(activeWindow->rect().center());
                QCursor::setPos(center);
            } else {
                QCursor::setPos(m_session.showSize->width() / 2, m_session.showSize->height() / 2);
            }
        }
    } else {
        QWidget *activeWindow = QApplication::activeWindow();
        if (activeWindow) {
            QCursor::setPos(activeWindow->mapToGlobal(m_ctrlMouseMove.centerPos));
        }
        m_ctrlMouseMove.lastPos = m_ctrlMouseMove.centerPos;
    }
}

void MouseLookController::captureCursorAsLastPos()
{
    const QPoint globalPos = QCursor::pos();
    QWidget *activeWindow = QApplication::activeWindow();
    if (activeWindow) {
        m_ctrlMouseMove.lastPos = activeWindow->mapFromGlobal(globalPos);
    }
}
