#ifndef KEYMAP_H
#define KEYMAP_H

#include <QDebug>
#include <QStringList>
#include <QVector>

#include "keycodes.h"
#include "keymapindex.h"
#include "keymaptypes.h"

// 解析后的游戏键位脚本模块（门面）。
// 数据结构见 keymaptypes.h，JSON 解析见 keymapparser.h，按键查询索引见 keymapindex.h。
// 入口：KeyMap::parse(json) → ParseResult；值由 InputConvertGame 持有并整体替换，
// MaskWidget / InputConvertMoba / MobaWheelToggleMode 只通过查询接口读取。
class KeyMap : public KeyMapTypes
{
public:
    KeyMap();

    struct ParseResult;

    // 解析入口：结构错误整份拒绝（ok=false，error 非空）；单节点格式错误跳过该节点并记入 warnings。
    static ParseResult parse(const QString &json);

    // 仅读取顶层元数据、不解析键位节点；供 UI 扫描脚本与自动切换共用。
    static ScriptMetadata parseMetadata(const QString &json);

    KeyNode switchKey() const;
    bool customMouseClick() const;
    QString cursorStyle() const;
    const MouseMoveSettings *mouseMove() const;
    const SteerWheelSettings *steerWheel() const;
    const MobaWheelSettings *mobaWheel() const;
    const MobaAttackSettings *mobaAttack() const;

    // 唯一 MOBA 判定：顶层 moba 标记或存在 MOBA 节点。
    bool moba() const;
    const QStringList &packages() const;

    // 节点查询：返回内部节点的只读指针，缺失时返回 nullptr。
    const KeyMapNode *nodeForKey(int key) const;
    const KeyMapNode *nodeForMouseButton(int button) const;
    // 修饰键查找：按 Ctrl → Shift → Alt → 普通 顺序回退；修饰键自身走普通查找。
    const KeyMapNode *bindingForKey(int key, Qt::KeyboardModifiers modifiers) const;
    // 仅匹配 Ctrl/Shift/Alt 修饰组合，其他修饰位忽略；结果与快捷施法键的 key 约定一致。
    static int modifierMask(Qt::KeyboardModifiers modifiers);
    static int bindingKey(int key, Qt::KeyboardModifiers modifiers);
    // KMT_MOBA_SKILL 的快速施法组合键：要求修饰掩码完全一致。
    const KeyMapNode *quickCastNodeForKey(int key, Qt::KeyboardModifiers modifiers) const;
    QVector<const KeyMapNode *> nodesOfType(KeyMapType type) const;

private:
    KeyMap(const KeyMapData &data, QStringList *warnings);

    KeyMapData m_data;
    KeyMapIndex m_index;
};

struct KeyMap::ParseResult
{
    bool ok = false;
    KeyMap keyMap;
    QStringList warnings;
    QString error;
};

#endif // KEYMAP_H
