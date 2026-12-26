#ifndef INPUTCONVERTGAME_UTILS_H
#define INPUTCONVERTGAME_UTILS_H

#include <QPointF>
#include <QQueue>
#include <QVector>
#include <QPainterPath>

double generateDouble(double min, double max);
QPointF generatePos(QPointF pos, double radius = 0.01, double k = 3.0);
QVector<QPointF> calculateControlPoints(const QVector<QPointF> &historyPoints);
QPainterPath generateLinePath(QPointF start, QPointF end);
QPainterPath generateBezierPath(const QVector<QPointF> &historyPoints);

// 沿二次贝塞尔曲线生成带时间戳的触摸移动队列
void generateCurvedDelayQueue(const QPointF &start, const QPointF &end, int stepCount, QQueue<QPointF> &queuePos, QQueue<quint32> &queueTimer);
double calcDistance(const QPointF &point1, const QPointF &point2);
QPointF pointAtPercent(const QPointF &start, const QPointF &end, double percent);

#endif // INPUTCONVERTGAME_UTILS_H
