#include "cursorstate.h"

#include <QtGlobal>

CursorState::CursorState(CursorHost *host) : m_host(host)
{
}

CursorFrame CursorState::makeFrame(const double nx, const double ny, const bool hideCursor) const
{
    CursorFrame frame;
    frame.valid = true;
    frame.nx = nx;
    frame.ny = ny;
    frame.hideCursor = hideCursor;
    frame.lolCursor = m_lolCursorStyle;
    frame.attackCursor = m_attackCursorActive;
    frame.ctrlCursor = m_ctrlCursorActive;
    return frame;
}

CursorFrame CursorState::onMouseMove(const QPointF &localPos, const QSize &frameSize, const QSize &showSize)
{
    if (m_hideCursor) {
        return CursorFrame();
    }

    if (m_showSize != showSize) {
        m_frameSize = frameSize;
        m_showSize = showSize;
    }

    // 归一化到 [0,1]：只关心鼠标在显示区内的相对位置，与视频帧分辨率解耦
    const double nx = qBound(0.0, localPos.x() / showSize.width(), 1.0);
    const double ny = qBound(0.0, localPos.y() / showSize.height(), 1.0);
    m_lastNx = nx;
    m_lastNy = ny;
    return makeFrame(nx, ny, m_hideCursor);
}

CursorFrame CursorState::onHideCursorChanged(const bool hide)
{
    m_hideCursor = hide;
    if (!m_host || !m_host->hasActiveWindow()) {
        return CursorFrame();
    }
    if (!hide && m_lolCursorStyle) {
        // 自定义映射下失去/恢复窗口激活时只恢复 PC 光标，保留 LOL 指针样式与原位置，
        // 避免手机端退回默认黄色箭头
        return makeFrame(m_lastNx, m_lastNy, false);
    }
    // 归一化中心点，不再依赖帧尺寸
    return makeFrame(0.5, 0.5, m_hideCursor);
}

CursorFrame CursorState::onCursorStyleChanged(const bool lolCursor)
{
    if (m_lolCursorStyle == lolCursor) {
        return CursorFrame();
    }
    m_lolCursorStyle = lolCursor;
    if (!m_lolCursorStyle) {
        m_attackCursorActive = false;
        m_ctrlCursorActive = false;
    }
    if (!m_hideCursor) {
        // 非隐藏模式（例如 MOBA 自定义映射）下鼠标移动帧会带上最新样式，这里先原地刷新一次
        return makeFrame(m_lastNx, m_lastNy, m_hideCursor);
    }
    return CursorFrame();
}

CursorFrame CursorState::onAttackCursorChanged(const bool active)
{
    m_attackCursorActive = active;
    if (m_hideCursor || m_lolCursorStyle) {
        // 隐藏模式下鼠标坐标事件被屏蔽，非隐藏模式下也可能没有新的鼠标移动，
        // 因此普攻状态变化时都需要主动下发一帧（非隐藏模式沿用最后鼠标位置，避免指针跳到中心）
        const double nx = m_hideCursor ? 0.5 : m_lastNx;
        const double ny = m_hideCursor ? 0.5 : m_lastNy;
        return makeFrame(nx, ny, m_hideCursor);
    }
    return CursorFrame();
}

CursorFrame CursorState::onCtrlCursorChanged(const bool active)
{
    m_ctrlCursorActive = active;
    if (m_hideCursor || m_lolCursorStyle) {
        // 与普攻一致：状态切换时主动下发一帧，非隐藏模式沿用最后鼠标位置
        const double nx = m_hideCursor ? 0.5 : m_lastNx;
        const double ny = m_hideCursor ? 0.5 : m_lastNy;
        return makeFrame(nx, ny, m_hideCursor);
    }
    return CursorFrame();
}
