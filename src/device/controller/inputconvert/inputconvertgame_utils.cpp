#include "inputconvertgame_utils.h"
#include <QRandomGenerator>
#include <QtMath>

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
