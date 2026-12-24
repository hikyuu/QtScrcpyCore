#ifndef ATTACKGESTURE_H
#define ATTACKGESTURE_H

#include <functional>
#include <memory>

#include <QMap>
#include <QPointF>
#include <QSet>
#include <QSize>

#include "touchmanager.h"

// 普攻/连点手势深模块。
// 唯一拥有：连点循环（key 集合、代际 token、活动句柄、调度）、技能/点击交互暂停令牌、
// MOBA 普攻（按住状态、三目标坐标、方位拖动、修饰键）。所有触摸注入都经构造注入的
// TouchManager 完成，模块自身不依赖 Controller/QWidget。
// 对外只暴露意图入口；统一取消语义 cancelAll() 一次完成全部停止与清理，
// 并保证仍按下的触摸先补发 UP 再失效句柄/token。
class AttackGesture
{
public:
    // 定时调度器；生产默认 QTimer::singleShot，测试注入确定性假时钟
    using Scheduler = std::function<void(int ms, std::function<void()> callback)>;
    // 随机整数源，语义同 QRandomGenerator::bounded(minInclusive, maxExclusive)
    using RandomInt = std::function<int(int minInclusive, int maxExclusive)>;

    struct AttackSettings
    {
        QPointF attackPos;
        QPointF minionPos;
        QPointF towerPos;
        double rate = 10;
    };

    AttackGesture(TouchManager *touchManager,
                  Scheduler scheduler = Scheduler(),
                  RandomInt randomInt = RandomInt());
    ~AttackGesture();

    AttackGesture(const AttackGesture &) = delete;
    AttackGesture &operator=(const AttackGesture &) = delete;

    // ---- 连点循环 ----
    void startBurst(int key, const QPointF &pos, double rate);
    void stopBurst(int key);
    static int clickIntervalFromRate(double rate);

    // ---- 技能/点击交互暂停 ----
    quint64 beginSkillInteraction(int key);
    void endSkillInteraction(int key, quint64 token);
    void clearSkillInteraction(int key);
    void beginClickInteraction(int key);
    void endClickInteraction(int key);
    void setSkillActive(bool active);
    bool skillActive() const;
    bool paused() const;

    // ---- MOBA 普攻 ----
    void pressAttack(int key, const AttackSettings &settings, bool shiftHeld, bool altHeld);
    bool pressDirection(int key, const QPointF &attackPos, double skillRatio);
    void moveAttack(const QPointF &localPos, const QSize &showSize, const QPointF &centerPos);
    bool setShiftHeld(bool held);
    bool setAltHeld(bool held);
    void release(int key);
    void stopAttack();
    void resetAttack();
    bool attackActive() const;
    bool directionDragging() const;

    // ---- 统一取消与查询 ----
    void cancelAll();
    bool pending() const;

    static QPointF calcPerspectiveSkillDistance(const QPointF &rawPos, const QPointF &centerPos, double skillRatio);

private:
    enum class AttackMode
    {
        None,
        Attack,
        Minion,
        Tower,
        MouseDirection,
    };

    void cycleClick(const QPointF &pos, int clickInterval, int key);
    void schedule(int ms, const std::function<void()> &callback);
    void releaseActiveBurstTouches();
    void detachAndClearBurstClicks();
    void startAttackLoop(int key, AttackMode mode, const QPointF &clickPos);
    void switchAttackTarget();
    bool onModifierChanged();

    TouchManager *m_touchManager = nullptr;
    Scheduler m_scheduler;
    RandomInt m_randomInt;
    std::shared_ptr<bool> m_alive;

    QSet<int> m_burstKeys;
    QMap<int, quint64> m_burstTokens;
    quint64 m_burstSerial = 0;
    QMap<int, TouchManager::TouchHandle> m_activeBurstHandles;

    QMap<int, quint64> m_skillPauseTokens;
    QMap<int, quint64> m_clickPauseTokens;
    quint64 m_skillPauseSerial = 0;
    bool m_skillActive = false;

    int m_attackKey = 0;
    int m_attackHoldKey = 0;
    AttackMode m_attackMode = AttackMode::None;
    bool m_attackDragging = false;
    bool m_shiftHeld = false;
    bool m_altHeld = false;
    QPointF m_attackAttackPos;
    QPointF m_attackMinionPos;
    QPointF m_attackTowerPos;
    QPointF m_attackBasePos;
    QPointF m_attackEndPos;
    double m_attackRate = 10;
    double m_attackSkillRatio = 3.3;
};

#endif // ATTACKGESTURE_H
