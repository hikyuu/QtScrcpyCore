#ifndef CURSORSTATE_H
#define CURSORSTATE_H

#include <QPointF>
#include <QSize>

// 光标相关 OS/Qt 依赖的窄接口：生产 adapter 保持现有行为（QApplication::activeWindow() != nullptr），
// 测试可用 fake 记录调用次数与控制返回值。
class CursorHost
{
public:
    virtual ~CursorHost() {}
    virtual bool hasActiveWindow() const = 0;
};

// CursorState 一次状态转换后是否/如何向手机端下发一帧光标位置与标志
struct CursorFrame
{
    bool valid = false;
    double nx = 0.5;
    double ny = 0.5;
    bool hideCursor = false;
    bool lolCursor = false;
    bool attackCursor = false;
    bool ctrlCursor = false;
};

// 光标状态的唯一模块：拥有 hideMouseCursor / lolCursorStyle / attackCursorActive / ctrlCursorActive /
// 最近归一化坐标与尺寸，并封装状态转换与不变量：
// - 隐藏状态下鼠标移动不更新最近坐标、不下发；
// - 关闭 lolCursorStyle 时同时清除 attackCursorActive 与 ctrlCursorActive；
// - 普攻 / Ctrl 状态变化只在隐藏或 lol 样式下才需要主动下发。
// Mouse 与 InputConvertGame 侧不再各自持有这些布尔，只消费 CursorState 返回的 CursorFrame。
class CursorState
{
public:
    explicit CursorState(CursorHost *host = nullptr);

    bool hideCursor() const { return m_hideCursor; }
    bool lolCursorStyle() const { return m_lolCursorStyle; }
    bool attackCursorActive() const { return m_attackCursorActive; }
    bool ctrlCursorActive() const { return m_ctrlCursorActive; }
    double lastNx() const { return m_lastNx; }
    double lastNy() const { return m_lastNy; }
    const QSize &showSize() const { return m_showSize; }

    // 鼠标移动：隐藏状态下返回 invalid；否则按 showSize 归一化并更新最近坐标
    CursorFrame onMouseMove(const QPointF &localPos, const QSize &frameSize, const QSize &showSize);
    // 隐藏/恢复光标：仅在宿主存在活动窗口时返回有效帧（保持现有行为）
    CursorFrame onHideCursorChanged(bool hide);
    // 指针样式切换：无效变更（相同值）返回 invalid；关闭 lol 样式时清除普攻与 Ctrl 状态
    CursorFrame onCursorStyleChanged(bool lolCursor);
    // 普攻状态切换：仅在隐藏或 lol 样式下返回有效帧
    CursorFrame onAttackCursorChanged(bool active);
    // Ctrl 按下状态切换（MOBA Ctrl+左键直接触摸指针）：仅在隐藏或 lol 样式下返回有效帧
    CursorFrame onCtrlCursorChanged(bool active);

private:
    CursorFrame makeFrame(double nx, double ny, bool hideCursor) const;

    CursorHost *m_host = nullptr;
    bool m_hideCursor = false;
    bool m_lolCursorStyle = false;
    bool m_attackCursorActive = false;
    bool m_ctrlCursorActive = false;
    double m_lastNx = 0.5;
    double m_lastNy = 0.5;
    QSize m_frameSize;
    QSize m_showSize;
};

#endif // CURSORSTATE_H
