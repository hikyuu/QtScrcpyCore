#include "gameloop.h"

#include <QTimer>

// loop tick interval used for delay queue timing (milliseconds)
static const int LOOP_INTERVAL_MS = 8;

GameLoop::GameLoop(QObject *parent) : QObject(parent)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(LOOP_INTERVAL_MS);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &GameLoop::onTimeout);
}

void GameLoop::addSource(std::function<void()> tick, std::function<bool()> pending)
{
    m_ticks.push_back(std::move(tick));
    m_pending.push_back(std::move(pending));
}

void GameLoop::ensureRunning()
{
    if (m_timer && !m_timer->isActive()) {
        m_timer->start();
    }
}

void GameLoop::stop()
{
    if (m_timer) {
        m_timer->stop();
    }
}

bool GameLoop::hasPendingWork() const
{
    for (const auto &pending : m_pending) {
        if (pending && pending()) {
            return true;
        }
    }
    return false;
}

void GameLoop::stopIfIdle()
{
    if (!m_timer || !m_timer->isActive()) {
        return;
    }
    if (!hasPendingWork()) {
        m_timer->stop();
    }
}

void GameLoop::onTimeout()
{
    // 按注册顺序推进各模块；本轮回调结束后若无待处理工作则停止，避免空闲唤醒 GUI 线程
    for (const auto &tick : m_ticks) {
        if (tick) {
            tick();
        }
    }
    stopIfIdle();
}
