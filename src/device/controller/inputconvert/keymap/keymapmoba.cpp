#include <QJsonArray>
#include <QKeySequence>

#include "keymapparser.h"

namespace {

int modifierMaskForKey(int key)
{
    switch (key) {
    case Qt::Key_Shift:
        return static_cast<int>(Qt::ShiftModifier);
    case Qt::Key_Control:
        return static_cast<int>(Qt::ControlModifier);
    case Qt::Key_Alt:
        return static_cast<int>(Qt::AltModifier);
    default:
        return 0;
    }
}

} // namespace

bool KeyMapParser::checkForMobaWheel(const QJsonObject &node)
{
    return checkItemPos(node, "characterCenterPos") && checkItemDouble(node, "speedRatio")
           && checkItemPos(node, "wheelCenterPos") && checkItemDouble(node, "skillOffset") && checkItemString(node, "skillCancelKey")
           && checkItemPos(node, "skillCancelPos");
}

void KeyMapParser::setMobaWheelMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type)
{
    if (!checkForMobaWheel(node)) {
        warn() << "json error: KMT_MOBA_WHEEL keyMapNodes node format error";
        return;
    }
    const bool hasKey = checkItemString(node, "key");
    QPair<ActionType, int> key = { AT_MOUSE, static_cast<int>(Qt::RightButton) };
    if (hasKey) {
        key = getItemKey(node, "key");
        if (key.first == AT_INVALID) {
            warn() << "json error: keyMapNodes node invalid key: " << node.value("key").toString();
            return;
        }
    }
    QPair<ActionType, int> skillCancelKey = getItemKey(node, "skillCancelKey");
    if (skillCancelKey.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid skillCancelKey: " << node.value("skillCancelKey").toString();
        return;
    }

    keyMapNode.type = type;
    keyMapNode.data.mobaWheel.keyNode.type = key.first;
    keyMapNode.data.mobaWheel.keyNode.key = key.second;

    keyMapNode.data.mobaWheel.cancelSkill.type = skillCancelKey.first;
    keyMapNode.data.mobaWheel.cancelSkill.key = skillCancelKey.second;
    keyMapNode.data.mobaWheel.cancelSkill.pos = getItemPos(node, "skillCancelPos");

    keyMapNode.data.mobaWheel.centerPos = getItemPos(node, "characterCenterPos");
    keyMapNode.data.mobaWheel.speedRatio = getItemDouble(node, "speedRatio");
    keyMapNode.data.mobaWheel.wheelPos = getItemPos(node, "wheelCenterPos");
    keyMapNode.data.mobaWheel.skillOffset = getItemDouble(node, "skillOffset");

    keyMapNode.data.mobaWheel.mouseMode = MobaWheelMouseMode::Hold;
    if (checkItemString(node, "mouseControlMode")) {
        const QString mode = getItemString(node, "mouseControlMode");
        if (mode == "toggle") {
            keyMapNode.data.mobaWheel.mouseMode = MobaWheelMouseMode::Toggle;
        } else if (mode != "hold") {
            warn() << "json error: KMT_MOBA_WHEEL invalid mouseControlMode:" << mode << ", fallback to hold";
        }
    }
    if (checkItemString(node, "releaseKey")) {
        QPair<ActionType, int> releaseKey = getItemKey(node, "releaseKey");
        if (releaseKey.first == AT_INVALID) {
            warn() << "json error: KMT_MOBA_WHEEL invalid releaseKey:" << node.value("releaseKey").toString();
        } else {
            keyMapNode.data.mobaWheel.releaseKey.type = releaseKey.first;
            keyMapNode.data.mobaWheel.releaseKey.key = releaseKey.second;
        }
    }

    keyMapNode.data.mobaWheel.latchKey.type = AT_KEY;
    keyMapNode.data.mobaWheel.latchKey.key = Qt::Key_A;
    if (checkItemString(node, "latchKey")) {
        QPair<ActionType, int> latchKey = getItemKey(node, "latchKey");
        if (latchKey.first == AT_INVALID) {
            warn() << "json error: KMT_MOBA_WHEEL invalid latchKey:" << node.value("latchKey").toString()
                       << ", fallback to Key_A";
        } else {
            keyMapNode.data.mobaWheel.latchKey.type = latchKey.first;
            keyMapNode.data.mobaWheel.latchKey.key = latchKey.second;
        }
    }

    keyMapNode.data.mobaWheel.directionCombineDelayMs = 100;
    if (checkItemDouble(node, "directionCombineDelay")) {
        const int delay = qRound(getItemDouble(node, "directionCombineDelay"));
        if (delay >= 0) {
            keyMapNode.data.mobaWheel.directionCombineDelayMs = delay;
        } else {
            warn() << "json error: KMT_MOBA_WHEEL invalid directionCombineDelay:" << delay;
        }
    }
}

void KeyMapParser::setMobaSkillMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, KeyMapType type)
{
    if (!checkForMobaSkill(node)) {
        warn() << "json error: KMT_MOBA_SKILL keyMapNodes node format error";
        return;
    }
    QPair<ActionType, int> key = getItemKey(node, "key");
    if (key.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("key").toString();
        return;
    }
    keyMapNode.type = type;
    keyMapNode.data.mobaSkill.keyNode.type = key.first;
    keyMapNode.data.mobaSkill.keyNode.key = key.second;
    keyMapNode.data.mobaSkill.keyNode.pos = getItemPos(node, "pos");

    // 读取技能灵敏度倍率（speedRatio 或 skillRatio）
    if (checkItemDouble(node, "speedRatio")) {
        keyMapNode.data.mobaSkill.skillRatio = getItemDouble(node, "speedRatio");
    } else if (checkItemDouble(node, "skillRatio")) {
        keyMapNode.data.mobaSkill.skillRatio = getItemDouble(node, "skillRatio");
    }

    keyMapNode.data.mobaSkill.stopMove = getItemBool(node, "stopMove");
    keyMapNode.data.mobaSkill.quickCast = getItemBool(node, "quickCast");

    // 可选：快速施法组合键（quickCastKey 必填，quickCastModifier 支持字符串或数组）
    keyMapNode.data.mobaSkill.quickCastKeyNode = KeyNode();
    const bool hasQuickCastKey = node.contains("quickCastKey");
    const bool hasQuickCastModifier = node.contains("quickCastModifier");
    if (hasQuickCastKey && !checkItemString(node, "quickCastKey")) {
        warn() << "json error: KMT_MOBA_SKILL invalid quickCastKey:" << node.value("quickCastKey").toString();
    } else if (checkItemString(node, "quickCastKey")) {
        int modifierMaskValue = 0;
        bool modifierValid = true;
        if (hasQuickCastModifier) {
            modifierValid = parseModifierMask(node, "quickCastModifier", modifierMaskValue);
        }
        const QPair<ActionType, int> quickCastKey = getItemKey(node, "quickCastKey");
        if (!modifierValid) {
            // parseModifierMask 已输出具体告警，这里忽略组合键但保留技能本身
        } else if (quickCastKey.first != AT_KEY) {
            warn() << "json error: KMT_MOBA_SKILL quickCastKey must be keyboard key:" << node.value("quickCastKey").toString();
        } else if (modifierMaskForKey(quickCastKey.second) != 0) {
            warn() << "json error: KMT_MOBA_SKILL quickCastKey cannot be modifier key:" << node.value("quickCastKey").toString();
        } else if (quickCastKey.second == key.second && modifierMaskValue == 0) {
            warn() << "json error: KMT_MOBA_SKILL quickCastKey duplicates key:" << node.value("quickCastKey").toString();
        } else {
            keyMapNode.data.mobaSkill.quickCastKeyNode.type = AT_KEY;
            keyMapNode.data.mobaSkill.quickCastKeyNode.key = quickCastKey.second + modifierMaskValue;
            keyMapNode.data.mobaSkill.quickCastKeyNode.modifier = modifierMaskValue;
            keyMapNode.data.mobaSkill.quickCastKeyNode.pos = keyMapNode.data.mobaSkill.keyNode.pos;
        }
    } else if (hasQuickCastModifier) {
        warn() << "json error: KMT_MOBA_SKILL quickCastModifier requires quickCastKey";
    }
}

bool KeyMapParser::parseModifierMask(const QJsonObject &node, const QString &name, int &mask)
{
    mask = 0;
    QStringList names;
    const QJsonValue value = node.value(name);
    if (value.isString()) {
        names.append(value.toString());
    } else if (value.isArray()) {
        const QJsonArray array = value.toArray();
        for (const QJsonValue &item : array) {
            if (!item.isString()) {
                warn() << "json error: KMT_MOBA_SKILL" << name << "array item must be string";
                return false;
            }
            names.append(item.toString());
        }
    } else {
        warn() << "json error: KMT_MOBA_SKILL" << name << "must be string or array";
        return false;
    }
    for (const QString &modifierName : names) {
        const int key = m_metaEnumKey.keyToValue(modifierName.toStdString().c_str());
        const int modifier = modifierMaskForKey(key);
        if (modifier == 0) {
            warn() << "json error: KMT_MOBA_SKILL invalid" << name << ":" << modifierName;
            return false;
        }
        mask |= modifier;
    }
    return true;
}

bool KeyMapParser::checkForMobaSkill(const QJsonObject &node)
{
    // speedRatio 和 skillRatio 是可选的
    return checkItemString(node, "key") && checkItemPos(node, "pos");
}

void KeyMapParser::setBurstClickMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, KeyMapType type)
{
    if (!checkForBurstClick(node)) {
        warn() << "json error: KMT_BURST_CLICK keyMapNodes node format error";
        return;
    }
    QPair<ActionType, int> key = getItemKey(node, "key");
    if (key.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("key").toString();
        return;
    }
    keyMapNode.type = type;
    keyMapNode.data.burstClick.keyNode.type = key.first;
    keyMapNode.data.burstClick.keyNode.key = key.second;
    keyMapNode.data.burstClick.keyNode.pos = getItemPos(node, "pos");
    keyMapNode.data.burstClick.rate = getItemDouble(node, "rate");
}

bool KeyMapParser::checkForBurstClick(const QJsonObject &node)
{
    return checkItemString(node, "key") && checkItemPos(node, "pos") && checkItemDouble(node, "rate");
}

void KeyMapParser::setMobaAttackMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, KeyMapType type)
{
    if (!checkForMobaAttack(node)) {
        warn() << "json error: KMT_MOBA_ATTACK keyMapNodes node format error";
        return;
    }
    // 普攻键默认鼠标左键，允许 JSON 用 key 覆盖
    QPair<ActionType, int> key = { AT_MOUSE, static_cast<int>(Qt::LeftButton) };
    if (checkItemString(node, "key")) {
        key = getItemKey(node, "key");
        if (key.first == AT_INVALID) {
            warn() << "json error: KMT_MOBA_ATTACK invalid key:" << node.value("key").toString();
            return;
        }
    }

    keyMapNode.type = type;
    keyMapNode.data.mobaAttack.keyNode.type = key.first;
    keyMapNode.data.mobaAttack.keyNode.key = key.second;
    // attackPos 兼容旧字段名 pos
    keyMapNode.data.mobaAttack.attackPos = checkItemPos(node, "attackPos") ? getItemPos(node, "attackPos") : getItemPos(node, "pos");
    keyMapNode.data.mobaAttack.minionPos = getItemPos(node, "minionPos");
    keyMapNode.data.mobaAttack.towerPos = getItemPos(node, "towerPos");
    // rate 控制连点间隔，缺省 10（即 100ms，实际最小间隔限制为 100ms）
    keyMapNode.data.mobaAttack.rate = 10;
    if (checkItemDouble(node, "rate")) {
        const double rate = getItemDouble(node, "rate");
        if (rate > 0) {
            keyMapNode.data.mobaAttack.rate = rate;
        } else {
            warn() << "json error: KMT_MOBA_ATTACK invalid rate:" << rate << ", fallback to 10";
        }
    }
    // 方位映射灵敏度兼容 attackRatio / speedRatio / skillRatio 三种字段名
    keyMapNode.data.mobaAttack.skillRatio = 3.3;
    if (checkItemDouble(node, "attackRatio")) {
        keyMapNode.data.mobaAttack.skillRatio = getItemDouble(node, "attackRatio");
    } else if (checkItemDouble(node, "speedRatio")) {
        keyMapNode.data.mobaAttack.skillRatio = getItemDouble(node, "speedRatio");
    } else if (checkItemDouble(node, "skillRatio")) {
        keyMapNode.data.mobaAttack.skillRatio = getItemDouble(node, "skillRatio");
    }
    if (keyMapNode.data.mobaAttack.skillRatio <= 0) {
        warn() << "json error: KMT_MOBA_ATTACK invalid ratio:" << keyMapNode.data.mobaAttack.skillRatio << ", fallback to 3.3";
        keyMapNode.data.mobaAttack.skillRatio = 3.3;
    }
    // 方位映射键缺省 Space，按住时普攻按鼠标方向释放，松开即抬起普攻
    keyMapNode.data.mobaAttack.directionKey.type = AT_KEY;
    keyMapNode.data.mobaAttack.directionKey.key = Qt::Key_Space;
    QString directionKeyName;
    if (checkItemString(node, "directionKey")) {
        directionKeyName = "directionKey";
    } else if (checkItemString(node, "lockKey")) {
        directionKeyName = "lockKey";
    } else if (checkItemString(node, "mouseDirectionKey")) {
        directionKeyName = "mouseDirectionKey";
    }
    if (!directionKeyName.isEmpty()) {
        const QPair<ActionType, int> directionKey = getItemKey(node, directionKeyName);
        if (directionKey.first != AT_KEY) {
            warn() << "json error: KMT_MOBA_ATTACK invalid" << directionKeyName << ":" << node.value(directionKeyName).toString();
        } else {
            keyMapNode.data.mobaAttack.directionKey.type = directionKey.first;
            keyMapNode.data.mobaAttack.directionKey.key = directionKey.second;
        }
    }
    setCommonProperties(node, keyMapNode);
}

bool KeyMapParser::checkForMobaAttack(const QJsonObject &node)
{
    return (checkItemPos(node, "attackPos") || checkItemPos(node, "pos")) && checkItemPos(node, "minionPos")
           && checkItemPos(node, "towerPos");
}
