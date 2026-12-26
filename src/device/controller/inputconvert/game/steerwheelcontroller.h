#ifndef STEERWHEELCONTROLLER_H
#define STEERWHEELCONTROLLER_H

#include <functional>

#include "game/gameinputcontext.h"
#include "game/gameinputsession.h"

class QKeyEvent;

// 方向盘模块：处理方向键/加速键、方向盘点击模式、8ms 延迟队列推进与收尾。
// SteerWheelState 仍由 GameInputContext 与 MOBA 轮盘共享，本模块负责方向盘侧的行为。
class SteerWheelController
{
public:
    SteerWheelController(GameInputSession &session, GameInputContext &context);

    void setStopMobaWheelTimerCallback(std::function<void()> callback);

    void processSteerWheel(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void tick();
    bool hasPendingWork() const;
    void cancel();

private:
    SteerWheelState &steer() { return m_context.steerWheel(); }

    void onWheelTimer(int key);
    void updatePosition(const QPointF &newPos);

    GameInputSession &m_session;
    GameInputContext &m_context;
    std::function<void()> m_onStopMobaWheelTimer;
};

#endif // STEERWHEELCONTROLLER_H
