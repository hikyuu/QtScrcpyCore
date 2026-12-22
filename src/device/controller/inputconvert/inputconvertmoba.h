#ifndef INPUTCONVERTMOBA_H
#define INPUTCONVERTMOBA_H

#include <QObject>
#include <QMap>
#include <QMouseEvent>
#include <QKeyEvent>
#include "keymap.h"

class InputConvertGame;
class MobaWheelToggleMode;

class InputConvertMoba : public QObject
{
    Q_OBJECT
public:
    explicit InputConvertMoba(InputConvertGame *game);
    ~InputConvertMoba() override;

    bool processMobaWheel(const QMouseEvent *from);
    void stopMobaWheel();
    bool processMobaMouseClick(const QMouseEvent *from);
    bool processMobaMouseMove(const QMouseEvent *from);
    void processMobaMouseMoveInternal();
    void processMobaSkill(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void onStopMobaWheelTimer();

    bool processMobaWheelKey(const QKeyEvent *from);
    void resetToggleState();
    void clearSkillPauseToken(int key);

    // KMT_MOBA_ATTACK：普通攻击本体（循环点击）与按住时的鼠标方位映射
    bool processMobaAttackMouse(const QMouseEvent *from, const KeyMap::KeyMapNode &node);
    bool handleMobaAttackDirectionKey(const QKeyEvent *from); // 方位键按下开始、松开释放
    bool handleMobaAttackModifierKey(const QKeyEvent *from);  // 普攻按住期间 Shift/Alt 动态切换目标
    void processMobaAttackKey(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void stopMobaAttack();       // 仅停止当前触摸/循环，保留普攻键按住状态
    void resetMobaAttackState(); // 失焦/重载时彻底清理，包括普攻键按住状态

private:
    bool processMobaWheelHold(const QMouseEvent *from);
    bool tryCancelMobaSkill(const QMouseEvent *from);

    enum class MobaAttackMode
    {
        None,
        Attack,
        Minion,
        Tower,
        MouseDirection,
    };

    void handleMobaAttackPress(const KeyMap::KeyMapNode &node, int key, Qt::KeyboardModifiers modifiers, const QPointF &localPos);
    void handleMobaAttackRelease(int key);
    void startMobaAttackLoop(int key, MobaAttackMode mode, const QPointF &clickPos); // 在指定坐标启动/重启连点循环
    void switchMobaAttackTarget(); // 普攻保持按下时根据当前修饰键切换循环目标
    void updateMobaAttackDirection(const QPointF &localPos);
    void syncAttackCursorState(); // 把当前是否处于普攻状态同步给手机端指针样式

    InputConvertGame *m_game;
    MobaWheelToggleMode *m_toggle = nullptr;

    int m_attackKey = 0;     // 当前正在注入触摸的键：普攻键或方位键，0 表示无活动触摸
    int m_attackHoldKey = 0; // 当前仍被按住的普攻键，用于方位键松开后恢复循环点击
    MobaAttackMode m_attackMode = MobaAttackMode::None;
    bool m_attackDragging = false; // true=方位拖动模式，false=循环点击模式
    bool m_attackShiftHeld = false;
    bool m_attackAltHeld = false;
    QPointF m_attackAttackPos; // 缓存当前普攻节点坐标，修饰键切换时复用
    QPointF m_attackMinionPos;
    QPointF m_attackTowerPos;
    double m_attackRate = 10;
    QPointF m_attackBasePos;
    QPointF m_attackEndPos;
    double m_attackSkillRatio = 3.3;
    QMap<int, quint64> m_skillPauseTokens;
};

#endif // INPUTCONVERTMOBA_H
