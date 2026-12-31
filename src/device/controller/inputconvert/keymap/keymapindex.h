#ifndef KEYMAPINDEX_H
#define KEYMAPINDEX_H

#include <QMultiHash>
#include <QVector>

#include "keymaptypes.h"

// 反向索引：按键/鼠标事件 → 节点下标。索引不持有节点指针，查询时由调用方传入节点数组，
// 因此索引可随 KeyMap 一起拷贝/移动而不失效。
class KeyMapIndex
{
public:
    KeyMapIndex();

    // 重建反向索引；源码中重复的 quickCastKey 会产生一条告警（写入 warnings，同时输出到日志）。
    void build(const QVector<KeyMapTypes::KeyMapNode> &nodes, QStringList *warnings = nullptr);

    const KeyMapTypes::KeyMapNode *nodeForKey(const QVector<KeyMapTypes::KeyMapNode> &nodes, int key) const;
    const KeyMapTypes::KeyMapNode *nodeForMouseButton(const QVector<KeyMapTypes::KeyMapNode> &nodes, int button) const;
    // 修饰键查找：按 Ctrl → Shift → Alt → 普通 顺序回退；修饰键自身走普通查找。
    const KeyMapTypes::KeyMapNode *bindingForKey(const QVector<KeyMapTypes::KeyMapNode> &nodes, int key, Qt::KeyboardModifiers modifiers) const;
    // KMT_MOBA_SKILL 的快速施法组合键：要求修饰掩码完全一致。
    const KeyMapTypes::KeyMapNode *quickCastNodeForKey(const QVector<KeyMapTypes::KeyMapNode> &nodes, int key, Qt::KeyboardModifiers modifiers) const;

    // 仅匹配 Ctrl/Shift/Alt 修饰组合，其他修饰位忽略；结果与快捷施法键的 key 约定一致。
    static int modifierMask(Qt::KeyboardModifiers modifiers);
    static int bindingKey(int key, Qt::KeyboardModifiers modifiers);
    static QVector<const KeyMapTypes::KeyMapNode *> nodesOfType(const QVector<KeyMapTypes::KeyMapNode> &nodes, KeyMapTypes::KeyMapType type);

private:
    QMultiHash<int, int> m_rmapKey;
    QMultiHash<int, int> m_rmapMouse;
    QMultiHash<int, int> m_rmapQuickCastKey;
};

#endif // KEYMAPINDEX_H
