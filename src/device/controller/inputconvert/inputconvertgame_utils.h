#ifndef INPUTCONVERTGAME_UTILS_H
#define INPUTCONVERTGAME_UTILS_H

#include <QPointF>
#include <QVector>
#include <QPainterPath>

double generateDouble(double min, double max);
QPointF generatePos(QPointF pos, double radius = 0.01, double k = 3.0);
QVector<QPointF> calculateControlPoints(const QVector<QPointF> &historyPoints);
QPainterPath generateLinePath(QPointF start, QPointF end);
QPainterPath generateBezierPath(const QVector<QPointF> &historyPoints);

#endif // INPUTCONVERTGAME_UTILS_H
