#ifndef INPUTLATENCY_H
#define INPUTLATENCY_H

#include <QJsonObject>
#include <QMutex>
#include <QVector>
#include <QtGlobal>

namespace qsc
{

// 跨线程共用的单调时钟（纳秒），用于串联 GUI 线程与控制线程上的各阶段时间戳
qint64 monotonicNanos();

struct LatencyStats
{
    int count = 0;
    double avgMs = 0.0;
    double p50Ms = 0.0;
    double p95Ms = 0.0;
    double p99Ms = 0.0;
    double maxMs = 0.0;
};

// 键鼠控制消息的本地阶段耗时埋点。
// 每个 Controller 持有一份，经 shared_ptr 共享给同设备的 ControlChannel 工作线程；
// 有锁但只在每次消息完成时写入一次，样本量小，开销可控。
class InputLatencyMetrics
{
public:
    // 默认保留最近 kRecentCapacity 个样本用于分位统计
    static const int kRecentCapacity = 1024;

    InputLatencyMetrics();

    // 记录一条控制消息的本地阶段时间戳（单调纳秒）：
    // startNs: GUI 事件入口；enqueueNs: 入队时刻；dequeueNs: 控制线程取出；
    // writeNs: 序列化并写入/刷新 socket 之后。
    void recordLocal(qint64 startNs, qint64 enqueueNs, qint64 dequeueNs, qint64 writeNs);

    LatencyStats inputToEnqueueStats(int recent = kRecentCapacity) const;
    LatencyStats queueWaitStats(int recent = kRecentCapacity) const;
    LatencyStats serializeWriteStats(int recent = kRecentCapacity) const;
    LatencyStats localTotalStats(int recent = kRecentCapacity) const;

    quint64 localCount() const;

    // 把纳秒样本汇总为毫秒分位统计（回环 RTT 结果直接复用）
    static LatencyStats summarize(const QVector<qint64> &valuesNs);

private:
    struct Ring
    {
        Ring();

        void add(qint64 value);
        QVector<qint64> recentValues(int maxCount) const;

        QVector<qint64> samples;
        int next = 0;
        quint64 total = 0;
    };

    mutable QMutex m_mutex;
    Ring m_inputToEnqueue;
    Ring m_queueWait;
    Ring m_serializeWrite;
    Ring m_localTotal;
};

// 阶段统计转 JSON：count/avgMs/p50Ms/p95Ms/p99Ms/maxMs
QJsonObject latencyStatsToJson(const LatencyStats &stats);

} // namespace qsc

#endif // INPUTLATENCY_H
