#ifndef TOUCHSLOTS_H
#define TOUCHSLOTS_H

#include <QMap>
#include <QPointF>

// 记录每个按键/鼠标按钮最近一次注入触摸的归一化位置，
// 供原始抬起位置缺失时（如拖拽、双击）复用。
// 键空间与原实现一致：Qt::Key、鼠标按钮和合成键（如 Qt::AltModifier + ...）均以 int 存储。
class TouchSlots
{
public:
    void record(int key, const QPointF &pos) { m_pos[key] = pos; }
    QPointF value(int key) const { return m_pos.value(key); }
    void remove(int key) { m_pos.remove(key); }
    void clear() { m_pos.clear(); }

private:
    QMap<int, QPointF> m_pos;
};

#endif // TOUCHSLOTS_H
