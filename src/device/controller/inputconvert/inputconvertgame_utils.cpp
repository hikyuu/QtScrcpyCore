#include "inputconvertgame_utils.h"
#include <QLine>
#include <QRandomGenerator>
#include <QTimeLine>
#include <QtMath>

// loop tick interval used for delay queue timing (milliseconds)
static const int LOOP_INTERVAL_MS = 8;

// 生成一个在[min, max)区间的随机 double
double generateDouble(double min, double max)
{
    return QRandomGenerator::global()->generateDouble() * (max - min) + min;
}

QPointF generatePos(QPointF pos, double radius, double k)
{
    double theta = QRandomGenerator::global()->generateDouble() * 2 * M_PI;
    double u = QRandomGenerator::global()->generateDouble();
    double r = radius * std::pow(u, 1.0 / k);
    double x = pos.x() + r * std::cos(theta);
    double y = pos.y() + r * std::sin(theta);
    return { x, y };
}

QVector<QPointF> calculateControlPoints(const QVector<QPointF> &historyPoints)
{
    QVector<QPointF> ctrlPoints;
    if (historyPoints.size() < 2)
        return ctrlPoints;

    if (historyPoints.size() == 2) {
        const QPointF dir = historyPoints[1] - historyPoints[0];
        const QPointF perpDir(-dir.y(), dir.x());

        auto randSignedOffset = [](const qreal min, const qreal max) -> qreal {
            qreal base = generateDouble(min, max);
            return QRandomGenerator::global()->bounded(2) ? base : -base;
        };

        qreal alpha = generateDouble(0.3, 0.7);
        qreal gamma = generateDouble(0.3, 0.7);
        qreal betaScale = randSignedOffset(0.1, 0.3);
        qreal deltaScale = randSignedOffset(0.1, 0.3);

        const QPointF control1 = historyPoints[0] + alpha * dir + betaScale * perpDir;
        const QPointF control2 = historyPoints[1] - gamma * dir + deltaScale * perpDir;
        ctrlPoints << control1 << control2 << historyPoints[1];
        return ctrlPoints;
    }

    QPointF tangent = historyPoints[2] - historyPoints[0];
    QPointF ctrl1 = historyPoints[1] + tangent * 0.5;
    QPointF dirPrev = historyPoints[1] - historyPoints[0];
    QPointF ctrl2 = historyPoints[2] - dirPrev * 0.5;
    ctrlPoints << ctrl1 << ctrl2 << historyPoints[2];
    return ctrlPoints;
}

QPainterPath generateLinePath(QPointF start, QPointF end)
{
    QPainterPath path;
    path.moveTo(start);
    path.lineTo(end);
    return path;
}

QPainterPath generateBezierPath(const QVector<QPointF> &historyPoints)
{
    QPainterPath path;
    if (historyPoints.isEmpty())
        return path;

    path.moveTo(historyPoints.first());

    if (historyPoints.size() >= 3) {
        path.moveTo(historyPoints[1]);
    }

    auto ctrlPoints = calculateControlPoints(historyPoints);

    switch (ctrlPoints.size()) {
    case 2:
        path.quadTo(ctrlPoints[0], ctrlPoints[1]);
        break;
    case 3:
        path.cubicTo(ctrlPoints[0], ctrlPoints[1], ctrlPoints[2]);
        break;
    default:
        path.lineTo(historyPoints.last());
    }
    return path;
}

void generateCurvedDelayQueue(const QPointF &start, const QPointF &end, int stepCount, QQueue<QPointF> &queuePos, QQueue<quint32> &queueTimer)
{
    QQueue<QPointF> queue;
    QQueue<quint32> queue2;

    QTimeLine timeline;
    timeline.setFrameRange(0, QRandomGenerator::global()->bounded(stepCount - 5, stepCount + 5)); // 500ms / 4ms = 125帧
    timeline.setEasingCurve(QEasingCurve::InOutQuad);                                             // 模拟加速度

    // 垂直偏移量（曲率控制因子）
    double offset = QLineF(start, end).length() * generateDouble(0.05, 0.1);

    // 计算起点到终点的方向向量
    double dx = end.x() - start.x();
    double dy = end.y() - start.y();

    // 计算垂直方向（始终指向坐标系上方）
    QPointF dir;
    if (dx >= 0) {              // 终点在起点右侧或相同x位置
        dir = QPointF(dy, -dx); // 逆时针旋转90度（指向坐标系上方）
    } else {                    // 终点在起点左侧
        dir = QPointF(-dy, dx); // 顺时针旋转90度（指向坐标系上方）
    }

    double len = std::hypot(dir.x(), dir.y());
    if (len > 0)
        dir /= len; // 单位化

    // 修改：在x方向0.3-0.7之间的随机位置设置控制点
    double ratio = generateDouble(0.2, 0.8);           // 生成0.3-0.7之间的随机比例
    QPointF basePoint = start + ratio * (end - start); // 在x方向的指定比例位置建立基准点
    QPointF ctrl1 = basePoint + dir * offset;          // 轻微上凸的控制点

    QPainterPath path;

    path.moveTo(start);
    path.quadTo(ctrl1, end); // 二次贝塞尔曲线

    for (int i = 1; i <= timeline.endFrame(); ++i) {
        qreal progress = timeline.easingCurve().valueForProgress(i / qreal(timeline.endFrame()));
        QPointF newPos = path.pointAtPercent(progress);

        queue.enqueue(newPos);
        queue2.enqueue(8 * LOOP_INTERVAL_MS);
    }
    queuePos = queue;
    queueTimer = queue2;
}

double calcDistance(const QPointF &point1, const QPointF &point2)
{
    return std::sqrt(std::pow(point2.x() - point1.x(), 2) + std::pow(point2.y() - point1.y(), 2));
}

QPointF pointAtPercent(const QPointF &start, const QPointF &end, double percent)
{
    // 1. 计算方向向量（终点 - 起点）
    QPointF direction = end - start;
    // 2. 将方向向量缩放至指定比例
    QPointF scaledDirection = direction * percent;
    // 3. 将缩放向量叠加到起点，得到目标点
    return start + scaledDirection;
}
