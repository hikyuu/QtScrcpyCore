#include "inputlatency.h"

#include <QMutex>
#include <QMutexLocker>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace qsc
{

qint64 monotonicNanos()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

namespace
{

qint64 elapsedNs(qint64 fromNs, qint64 toNs)
{
    return toNs > fromNs ? (toNs - fromNs) : 0;
}

} // namespace

InputLatencyMetrics::Ring::Ring() : samples(InputLatencyMetrics::kRecentCapacity, 0) {}

void InputLatencyMetrics::Ring::add(qint64 value)
{
    samples[next] = value;
    next = (next + 1) % samples.size();
    ++total;
}

QVector<qint64> InputLatencyMetrics::Ring::recentValues(int maxCount) const
{
    QVector<qint64> result;
    if (total == 0 || maxCount <= 0) {
        return result;
    }
    const int available = static_cast<int>(qMin<quint64>(total, static_cast<quint64>(samples.size())));
    const int take = qMin(maxCount, available);
    result.reserve(take);
    // 从最旧到最新顺序取出最近 take 个样本
    const int start = (next - take + samples.size()) % samples.size();
    for (int i = 0; i < take; ++i) {
        result.append(samples.at((start + i) % samples.size()));
    }
    return result;
}

LatencyStats InputLatencyMetrics::summarize(const QVector<qint64> &valuesNs)
{
    LatencyStats stats;
    stats.count = valuesNs.size();
    if (stats.count == 0) {
        return stats;
    }

    QVector<double> valuesMs;
    valuesMs.reserve(stats.count);
    double sum = 0.0;
    double maxMs = 0.0;
    for (int i = 0; i < valuesNs.size(); ++i) {
        const double ms = static_cast<double>(valuesNs.at(i)) / 1000000.0;
        valuesMs.append(ms);
        sum += ms;
        if (ms > maxMs) {
            maxMs = ms;
        }
    }
    std::sort(valuesMs.begin(), valuesMs.end());

    auto percentile = [&valuesMs](double p) {
        const int n = valuesMs.size();
        if (n <= 0) {
            return 0.0;
        }
        int index = static_cast<int>(std::ceil(p * n)) - 1;
        if (index < 0) {
            index = 0;
        }
        if (index >= n) {
            index = n - 1;
        }
        return valuesMs.at(index);
    };

    stats.avgMs = sum / stats.count;
    stats.p50Ms = percentile(0.50);
    stats.p95Ms = percentile(0.95);
    stats.p99Ms = percentile(0.99);
    stats.maxMs = maxMs;
    return stats;
}

InputLatencyMetrics::InputLatencyMetrics() {}

void InputLatencyMetrics::recordLocal(qint64 startNs, qint64 enqueueNs, qint64 dequeueNs, qint64 writeNs)
{
    const qint64 inputToEnqueue = elapsedNs(startNs, enqueueNs);
    const qint64 queueWait = elapsedNs(enqueueNs, dequeueNs);
    const qint64 serializeWrite = elapsedNs(dequeueNs, writeNs);
    const qint64 total = elapsedNs(startNs, writeNs);

    QMutexLocker locker(&m_mutex);
    m_inputToEnqueue.add(inputToEnqueue);
    m_queueWait.add(queueWait);
    m_serializeWrite.add(serializeWrite);
    m_localTotal.add(total);
}

LatencyStats InputLatencyMetrics::inputToEnqueueStats(int recent) const
{
    QMutexLocker locker(&m_mutex);
    return summarize(m_inputToEnqueue.recentValues(recent));
}

LatencyStats InputLatencyMetrics::queueWaitStats(int recent) const
{
    QMutexLocker locker(&m_mutex);
    return summarize(m_queueWait.recentValues(recent));
}

LatencyStats InputLatencyMetrics::serializeWriteStats(int recent) const
{
    QMutexLocker locker(&m_mutex);
    return summarize(m_serializeWrite.recentValues(recent));
}

LatencyStats InputLatencyMetrics::localTotalStats(int recent) const
{
    QMutexLocker locker(&m_mutex);
    return summarize(m_localTotal.recentValues(recent));
}

quint64 InputLatencyMetrics::localCount() const
{
    QMutexLocker locker(&m_mutex);
    return m_localTotal.total;
}

QJsonObject latencyStatsToJson(const LatencyStats &stats)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("count"), stats.count);
    obj.insert(QStringLiteral("avgMs"), stats.avgMs);
    obj.insert(QStringLiteral("p50Ms"), stats.p50Ms);
    obj.insert(QStringLiteral("p95Ms"), stats.p95Ms);
    obj.insert(QStringLiteral("p99Ms"), stats.p99Ms);
    obj.insert(QStringLiteral("maxMs"), stats.maxMs);
    return obj;
}

} // namespace qsc
