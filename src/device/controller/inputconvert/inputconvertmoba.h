#ifndef INPUTCONVERTMOBA_H
#define INPUTCONVERTMOBA_H

#include <QObject>
#include <QHash>
#include <QMap>
#include <QMouseEvent>
#include <QKeyEvent>
#include "keymap.h"

class InputConvertGame;
class GameInputContext;
class AttackGesture;
class MobaWheelToggleMode;

class InputConvertMoba : public QObject
{
    Q_OBJECT
public:
    InputConvertMoba(InputConvertGame *game, GameInputContext &context, AttackGesture &attack);
    ~InputConvertMoba() override;

    // 按键侧 MOBA 交互的唯一入口：按固定顺序处理方位键 → 普攻修饰键 → 轮盘修饰键
    bool handleMobaInteractionKey(const QKeyEvent *from);

    // 追踪 Ctrl 按下/松开：仅记录状态供手机端切换 Ctrl 指针样式，不消费事件
    void trackMobaCtrlCursorKey(const QKeyEvent *from);

    bool processMobaWheel(const QMouseEvent *from);
    void stopMobaWheel();
    bool processMobaMouseClick(const QMouseEvent *from);
    bool processMobaMouseMove(const QMouseEvent *from);
    void processMobaMouseMoveInternal();
    void processMobaSkill(const KeyMap::KeyMapNode &node, const QKeyEvent *from, bool quickCastBinding = false);
    // 技能抬起统一按按下时记录的绑定键收尾；返回 true 表示已消费
    bool handleMobaSkillRelease(const QKeyEvent *from);
    void onStopMobaWheelTimer();

    bool processMobaWheelKey(const QKeyEvent *from);
    bool handleMobaWheelModifierKey(const QKeyEvent *from); // Ctrl 按住期间锁存轮盘方向，松开恢复
    void resetToggleState();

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
    bool tryCancelMobaSkillByKey(const QKeyEvent *from);
    bool isMobaSkillAiming() const;
    void cancelMobaSkill(const KeyMap::KeyNode &cancelSkill);

    void handleMobaAttackPress(const KeyMap::KeyMapNode &node, int key, Qt::KeyboardModifiers modifiers);
    void handleMobaAttackRelease(int key);
    void updateMobaAttackDirection(const QPointF &localPos);
    void syncAttackCursorState(); // 把当前是否处于普攻状态同步给手机端指针样式

    GameInputContext &m_context;
    InputConvertGame *m_game;
    AttackGesture &m_attack;
    MobaWheelToggleMode *m_toggle = nullptr;

    struct MobaSkillPressState
    {
        int physicalKey = 0;
        int bindingKey = 0;
        bool quickCast = false;
    };

    Qt::MouseButton m_wheelCancelButton = Qt::NoButton; // 轮盘键用于取消施法后，抬起时不再进入轮盘逻辑
    bool m_customTouching = false; // Ctrl+左键注入的触摸是否仍按住（用于拖拽移动与抬起）
    QHash<int, MobaSkillPressState> m_activeSkillPresses; // key = 按下时的绑定键
};

#endif // INPUTCONVERTMOBA_H
