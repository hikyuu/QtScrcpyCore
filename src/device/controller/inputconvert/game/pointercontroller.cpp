#include "pointercontroller.h"
#include "mouselookcontroller.h"

#include <Windows.h>

#include <QApplication>
#include <QCursor>
#include <QDebug>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QWidget>

#include "keymap.h"

PointerController::PointerController(GameInputSession &session, MouseLookController &mouseLook)
    : m_session(session), m_mouseLook(mouseLook)
{
    m_session.pointerMode = false;
}

void PointerController::setPointerMode(bool mode)
{
    m_pointerMode = mode;
    m_session.pointerMode = mode;
}

void PointerController::switchMouse(const KeyMap::KeyMapNode &node, const QKeyEvent *from)
{
    bool forceSwitchOn = node.forceSwitchOn;
    bool forceSwitchOff = node.forceSwitchOff;
    bool switchMap = node.switchMap;
    if (!switchMap || QEvent::KeyRelease != from->type())
        return;
    switchMouse(node, forceSwitchOn, forceSwitchOff);
}

void PointerController::switchMouse(const KeyMap::KeyMapNode &node, bool forceSwitchOn, bool forceSwitchOff)
{
    // 只显示鼠标不关闭鼠标
    bool newPointerMode;
    if (forceSwitchOn) {
        newPointerMode = true;
    } else if (forceSwitchOff) {
        newPointerMode = false;
    } else {
        newPointerMode = !m_pointerMode;
    }
    qDebug() << "switchMouse pointerMode:" << newPointerMode;
    if (newPointerMode != m_pointerMode) {
        hideMouseCursor(!newPointerMode);
        m_mouseLook.setMousePos(node);
        setPointerMode(newPointerMode);
    }
}

void PointerController::hideMouseCursor(const bool hide)
{
    m_cursorState.onHideCursorChanged(hide);
    if (hide) {
#ifdef QT_NO_DEBUG
        QGuiApplication::setOverrideCursor(QCursor(Qt::BlankCursor));
#else
        QGuiApplication::setOverrideCursor(QCursor(Qt::CrossCursor));
#endif
        //防止页面切换时移动视角失效
#ifdef Q_OS_WIN32
        QWidget *activeWindow = QApplication::activeWindow();
        if (activeWindow) {
            RECT rect; // 定义一个 RECT 结构体，表示锁定的范围
            QPointF topLeft = activeWindow->mapToGlobal(activeWindow->rect().topLeft());
            rect.top = topLeft.y() + m_session.showSize->height() / 2;
            rect.left = topLeft.x() + m_session.showSize->width() / 2;
            rect.bottom = topLeft.y() + m_session.showSize->height() / 2 + 1;
            rect.right = topLeft.x() + m_session.showSize->width() / 2 + 1;
            ClipCursor(&rect);
            qDebug() << "lock mouse" << rect.top << rect.left << rect.bottom << rect.right << *m_session.showSize;
        }
#endif
    } else {
#ifdef Q_OS_WIN32
        ClipCursor(nullptr); // 解除锁定
#endif
        QGuiApplication::restoreOverrideCursor();
    }
    if (onMouseCursorHided) {
        onMouseCursorHided(hide);
    }
}

void PointerController::setCursorStyle(bool lolCursor)
{
    m_cursorState.onCursorStyleChanged(lolCursor);
    if (onCursorStyleChanged) {
        onCursorStyleChanged(lolCursor);
    }
}

void PointerController::setAttackCursor(bool active)
{
    if (m_cursorState.attackCursorActive() == active) {
        return;
    }
    m_cursorState.onAttackCursorChanged(active);
    if (onAttackCursorChanged) {
        onAttackCursorChanged(active);
    }
}

void PointerController::setCtrlCursor(bool active)
{
    if (m_cursorState.ctrlCursorActive() == active) {
        return;
    }
    m_cursorState.onCtrlCursorChanged(active);
    if (onCtrlCursorChanged) {
        onCtrlCursorChanged(active);
    }
}
