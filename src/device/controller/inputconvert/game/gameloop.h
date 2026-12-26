#ifndef GAMELOOP_H
#define GAMELOOP_H

#include <functional>

#include <QObject>
#include <QVector>

class QTimer;

// 游戏输入唯一的 8ms 节拍源。
// 各交互模块只需注册 tick / pending 查询，循环按需启停与交互 epoch 统一在此维护。
class GameLoop : public QObject
{
    Q_OBJECT
public:
    explicit GameLoop(QObject *parent = nullptr);

    void addSource(std::function<void()> tick, std::function<bool()> pending);
    void ensureRunning();
    void stopIfIdle();
    bool hasPendingWork() const;
    void stop();

    quint64 epoch() const { return m_epoch; }
    void invalidateEpoch() { ++m_epoch; }

private:
    void onTimeout();

    QTimer *m_timer = nullptr;
    QVector<std::function<void()>> m_ticks;
    QVector<std::function<bool()>> m_pending;
    quint64 m_epoch = 1;
};

#endif // GAMELOOP_H
