#include <QJsonArray>
#include <QKeySequence>

#include "keymapparser.h"

void KeyMapParser::setKeyMapNode(const QJsonObject &node, KeyMapNode &keyMapNode, const QString &dualMode)
{
    KeyMapType type = getItemKeyMapType(node, "type");
    switch (type) {
    case KMT_CLICK: {
        setClickMapNode(keyMapNode, node, type, dualMode);
    } break;
    case KMT_CLICK_TWICE: {
        setClickTwiceMapNode(keyMapNode, node, type, dualMode);
    } break;
    case KMT_CLICK_MULTI: {
        setClickMultiMapNode(keyMapNode, node, type, dualMode);
    } break;
    case KMT_STEER_WHEEL: {
        setSteerWheelMapNode(keyMapNode, node, type);
    } break;
    case KMT_DRAG: {
        setDragMapNode(keyMapNode, node, type, dualMode);
    } break;
    case KMT_ANDROID_KEY: {
        setAndroidKeyMapNode(keyMapNode, node, type, dualMode);
    } break;
    case KMT_ROTARY_TABLE: {
        setRotaryTableMapNode(keyMapNode, node, type, dualMode);
    } break;
    case KMT_DUAL_MODE: {
        setDualModeMapNode(keyMapNode, node, type);
    } break;
    case KMT_PRESS_RELEASE: {
        setPressReleaseMapNode(keyMapNode, node, type, dualMode);
    } break;
    case KMT_MOBA_WHEEL: {
        setMobaWheelMapNode(keyMapNode, node, type);
    } break;
    case KMT_MOBA_SKILL: {
        setMobaSkillMapNode(keyMapNode, node, type);
    } break;
    case KMT_BURST_CLICK: {
        setBurstClickMapNode(keyMapNode, node, type);
    } break;
    case KMT_MOBA_ATTACK: {
        setMobaAttackMapNode(keyMapNode, node, type);
    } break;
    default:
        warn() << "json error: keyMapNodes invalid node type:" << node.value("type").toString();
    }
}

void KeyMapParser::setPressReleaseMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, KeyMapType type, const QString &dualMode)
{
    if (!checkForPressRelease(node)) {
        warn() << "json error: keyMapNodes node format error" << node;
        return;
    }
    QPair<ActionType, int> key = getItemKey(node, "key");
    if (key.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("key").toString();
        return;
    }
    keyMapNode.type = type;
    keyMapNode.data.pressRelease.keyNode.type = key.first;
    keyMapNode.data.pressRelease.keyNode.key = key.second;
    keyMapNode.data.pressRelease.pressPos = getItemPos(node, "pressPos");
    keyMapNode.data.pressRelease.releasePos = getItemPos(node, "releasePos");
    keyMapNode.switchMap = true;
    if (checkItemBool(node, "switchMap")) {
        keyMapNode.switchMap = getItemBool(node, "switchMap");
    }
}

void KeyMapParser::setDualModeMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type)
{
    if (!checkForDualMode(node)) {
        warn() << "json error: keyMapNodes node format error" << node;
        return;
    }
    QPair<ActionType, int> key = getItemKey(node, "key");
    if (key.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("key").toString();
        return;
    }
    QJsonObject accurateNode = node.value("accurate").toObject();
    if (!accurateNode.contains("type") || !accurateNode.value("type").isString()) {
        warn() << "json error: DualModeKeyMapNode accurateNode have not find node type";
        return;
    }
    QJsonObject mouse = node.value("mouse").toObject();
    if (!accurateNode.contains("type") || !accurateNode.value("type").isString()) {
        warn() << "json error: DualModeKeyMapNode mouse have not find node type";
        return;
    }
    accurateNode.insert("key", node.value("key"));
    setKeyMapNode(accurateNode, keyMapNode, "accurate");

    mouse.insert("key", node.value("key"));
    setKeyMapNode(mouse, keyMapNode, "mouse");
    keyMapNode.type = type;
    setCommonProperties(node, keyMapNode);
}

void KeyMapParser::setRotaryTableMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString dualMode)
{
    if (!checkForRotaryTable(node)) {
        warn() << "json error: KMT_ROTARY_TABLE keyMapNodes node format error" << node;
        return;
    }
    QPair<ActionType, int> key = getItemKey(node, "key");
    if (key.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("key").toString();
        return;
    }
    keyMapNode.type = type;

    if (checkItemDouble(node, "speedRatio")) {
        float ratio = static_cast<float>(getItemDouble(node, "speedRatio"));
        keyMapNode.data.rotaryTable.speedRatio.setX(ratio);
        keyMapNode.data.rotaryTable.speedRatio.setY(ratio);
    } else {
        keyMapNode.data.rotaryTable.speedRatio.setX(1.0f);
        keyMapNode.data.rotaryTable.speedRatio.setY(1.0f);
    }

    keyMapNode.data.rotaryTable.delay = 0;
    if (checkItemDouble(node, "delay")) {
        int delay = static_cast<int>(getItemDouble(node, "delay"));
        keyMapNode.data.rotaryTable.delay = delay;
    }

    keyMapNode.data.rotaryTable.keyNode.type = key.first;
    keyMapNode.data.rotaryTable.keyNode.key = key.second;
    keyMapNode.data.rotaryTable.keyNode.pos = getItemPos(node, "pos");

    if (checkItemDouble(node, "radius")) {
        keyMapNode.data.rotaryTable.keyNode.radius = getItemDouble(node, "radius");
    } else {
        keyMapNode.data.rotaryTable.keyNode.radius = 0.005;
    }

    keyMapNode.data.rotaryTable.keyNode.androidKey = static_cast<AndroidKeycode>(static_cast<int>(getItemDouble(node, "androidKey")));
    setCommonProperties(node, keyMapNode);
    setDualMode(keyMapNode, dualMode, keyMapNode.data.rotaryTable.keyNode, type);
}
void KeyMapParser::setAndroidKeyMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString string)
{
    // safe check
    if (!checkForAndroidKey(node)) {
        warn() << "json error: KMT_ANDROID_KEY keyMapNodes node format error" << node;
        return;
    }

    QPair<ActionType, int> key = getItemKey(node, "key");
    if (key.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("key").toString();
        return;
    }
    keyMapNode.type = type;
    keyMapNode.data.androidKey.keyNode.type = key.first;
    keyMapNode.data.androidKey.keyNode.key = key.second;
    keyMapNode.data.androidKey.keyNode.androidKey = static_cast<AndroidKeycode>(static_cast<int>(getItemDouble(node, "androidKey")));
    //    qDebug() << keyMapNode.data.androidKey.keyNode.androidKey;
    setCommonProperties(node, keyMapNode);
    setDualMode(keyMapNode, string, keyMapNode.data.androidKey.keyNode, type);
}
void KeyMapParser::setDragMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString dualMode)
{
    // safe check
    if (!checkForDrag(node)) {
        warn() << "json error: KMT_DRAG keyMapNodes node format error";
        return;
    }

    QPair<ActionType, int> key = getItemKey(node, "key");
    if (key.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("key").toString();
        return;
    }
    keyMapNode.type = type;
    keyMapNode.data.drag.keyNode.type = key.first;
    keyMapNode.data.drag.keyNode.key = key.second;
    keyMapNode.data.drag.keyNode.pos = getItemPos(node, "startPos");
    keyMapNode.data.drag.keyNode.extendPos = getItemPos(node, "endPos");
    setCommonProperties(node, keyMapNode);
    setDualMode(keyMapNode, dualMode, keyMapNode.data.drag.keyNode, type);
}
void KeyMapParser::setSteerWheelMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type)
{
    // safe check
    if (!checkForSteerWhell(node)) {
        warn() << "json error: KMT_STEER_WHEEL keyMapNodes node format error";
        return;
    }
    QPair<ActionType, int> leftKey = getItemKey(node, "leftKey");
    QPair<ActionType, int> rightKey = getItemKey(node, "rightKey");
    QPair<ActionType, int> upKey = getItemKey(node, "upKey");
    QPair<ActionType, int> downKey = getItemKey(node, "downKey");

    if (leftKey.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("leftKey").toString();
        return;
    }
    if (rightKey.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("rightKey").toString();
        return;
    }
    if (upKey.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("upKey").toString();
        return;
    }
    if (downKey.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("downKey").toString();
        return;
    }

    keyMapNode.type = type;
    keyMapNode.data.steerWheel.left = { leftKey.first, leftKey.second, QPointF(0, 0), QPointF(0, 0), getItemDouble(node, "leftOffset") };
    keyMapNode.data.steerWheel.right = { rightKey.first, rightKey.second, QPointF(0, 0), QPointF(0, 0), getItemDouble(node, "rightOffset") };
    keyMapNode.data.steerWheel.up = { upKey.first, upKey.second, QPointF(0, 0), QPointF(0, 0), getItemDouble(node, "upOffset") };
    keyMapNode.data.steerWheel.down = { downKey.first, downKey.second, QPointF(0, 0), QPointF(0, 0), getItemDouble(node, "downOffset") };

    keyMapNode.data.steerWheel.centerPos = getItemPos(node, "centerPos");

    keyMapNode.data.steerWheel.simulateWheel = true;
    keyMapNode.data.steerWheel.keepMove = false;
    keyMapNode.data.steerWheel.fixedStick = false;
    keyMapNode.data.steerWheel.scaleRatio = 0.6;

    if (checkItemString(node, "fixedKey")) {
        QPair<ActionType, int> fixedKey = getItemKey(node, "fixedKey");
        if (fixedKey.first == AT_INVALID) {
            warn() << "json error: keyMapNodes fixedKey invalid: " << node.value("fixedKey").toString();
        }
        keyMapNode.data.steerWheel.fixedKey = { fixedKey.first, fixedKey.second };
    }
    if (checkItemDouble(node, "scaleRatio")) {
        keyMapNode.data.steerWheel.scaleRatio = getItemDouble(node, "scaleRatio");
    }
    qDebug() << "steer wheel scale ratio:" << checkItemDouble(node, "scaleRatio") << getItemDouble(node, "scaleRatio");

    if (checkItemBool(node, "simulateWheel")) {
        keyMapNode.data.steerWheel.simulateWheel = getItemBool(node, "simulateWheel");
    }
    if (checkItemBool(node, "keepMove")) {
        keyMapNode.data.steerWheel.keepMove = getItemBool(node, "keepMove");
    }
    if (checkItemBool(node, "fixedStick")) {
        keyMapNode.data.steerWheel.fixedStick = getItemBool(node, "fixedStick");
    }

    setSteerWheelSwitchMode(node, keyMapNode);
    setBoost(node, keyMapNode);
}
void KeyMapParser::setClickMultiMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode)
{
    if (!checkForClickMulti(node)) {
        warn() << "json error: KMT_CLICK_MULTI keyMapNodes node format error";
        return;
    }
    QPair<ActionType, int> key = getItemKey(node, "key");
    if (key.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("key").toString();
        return;
    }
    QJsonObject clickNode;
    QJsonArray clickNodes = node.value("clickNodes").toArray();

    if (clickNodes.size() >= MAX_DELAY_CLICK_NODES) {
        warn() << "clickNodes too much, up to " << MAX_DELAY_CLICK_NODES;
        return;
    }
    keyMapNode.data.clickMulti.pressTime = 0;
    if (checkItemDouble(node, "pressTime")) {
        keyMapNode.data.clickMulti.pressTime = getItemDouble(node, "pressTime");
    }
    keyMapNode.type = type;
    keyMapNode.data.clickMulti.keyNode.type = key.first;
    keyMapNode.data.clickMulti.keyNode.key = key.second;

    keyMapNode.data.clickMulti.keyNode.delayClickNodesCount = 0;

    for (int _i = 0; _i < clickNodes.size(); _i++) {
        clickNode = clickNodes.at(_i).toObject();
        DelayClickNode delayClickNode;
        delayClickNode.delay = getItemDouble(clickNode, "delay");
        delayClickNode.pos = getItemPos(clickNode, "pos");
        if (checkItemDouble(clickNode, "pressTime")) {
            delayClickNode.pressTime = getItemDouble(clickNode, "pressTime");
        }
        keyMapNode.data.clickMulti.keyNode.delayClickNodes[_i] = delayClickNode;
        keyMapNode.data.clickMulti.keyNode.delayClickNodesCount++;
    }
    setCommonProperties(node, keyMapNode);
    setDualMode(keyMapNode, dualMode, keyMapNode.data.clickMulti.keyNode, type);
}
void KeyMapParser::setClickTwiceMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode)
{
    if (!checkForClickTwice(node)) {
        warn() << "json error: KMT_CLICK_TWICE keyMapNodes node format error";
        return;
    }

    QPair<ActionType, int> key = getItemKey(node, "key");
    if (key.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("key").toString();
        return;
    }
    keyMapNode.type = type;
    keyMapNode.data.click.keyNode.type = key.first;
    keyMapNode.data.click.keyNode.key = key.second;
    keyMapNode.data.click.keyNode.pos = getItemPos(node, "pos");
    keyMapNode.data.click.keyNode.androidKey = static_cast<AndroidKeycode>(static_cast<int>(getItemDouble(node, "androidKey")));
    setCommonProperties(node, keyMapNode);
    setDualMode(keyMapNode, dualMode, keyMapNode.data.click.keyNode, type);
}

void KeyMapParser::setClickMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode)
{
    if (!checkForClick(node)) {
        warn() << "json error: KMT_CLICK keyMapNodes node format error";
        return;
    }
    QPair<ActionType, int> key = getItemKey(node, "key");
    if (key.first == AT_INVALID) {
        warn() << "json error: KMT_CLICK keyMapNodes node invalid key: " << node.value("key").toString();
        return;
    }
    keyMapNode.type = type;
    keyMapNode.data.click.keyNode.type = key.first;
    keyMapNode.data.click.keyNode.key = key.second;
    if (checkItemString(node, "modifier")) {
        const QPair<ActionType, int> modifierKey = getItemKey(node, "modifier");
        int modifier;
        switch (modifierKey.second) {
        case Qt::Key_Shift:
            modifier = Qt::ShiftModifier;
            break;
        case Qt::Key_Control:
            modifier = Qt::ControlModifier;
            break;
        case Qt::Key_Alt:
            modifier = Qt::AltModifier;
            break;
        default:
            warn() << "json error: key:" << QKeySequence(key.second).toString() << "modifier invalid:" << QKeySequence(modifierKey.second).toString();
            return;
        }

        qDebug() << "key:" << QKeySequence(key.second).toString() << "modifier:" << QKeySequence(modifierKey.second).toString();

        keyMapNode.data.click.keyNode.key += modifier;
        keyMapNode.data.click.keyNode.modifier = modifier;
    }
    if (checkItemDouble(node, "radius")) {
        keyMapNode.data.click.keyNode.radius = getItemDouble(node, "radius");
    } else {
        keyMapNode.data.click.keyNode.radius = 0.015;
    }
    keyMapNode.data.click.keyNode.pos = getItemPos(node, "pos");
    keyMapNode.data.click.keyNode.androidKey = static_cast<AndroidKeycode>(static_cast<int>(getItemDouble(node, "androidKey")));
    setCommonProperties(node, keyMapNode);
    setDualMode(keyMapNode, dualMode, keyMapNode.data.click.keyNode, type);
}

void KeyMapParser::setCommonProperties(const QJsonObject &node, KeyMapNode &keyMapNode)
{
    keyMapNode.switchMap = false;
    keyMapNode.freshMouseMove = false;
    keyMapNode.forceSwitchOn = false;
    keyMapNode.forceSwitchOff = false;
    keyMapNode.focusOn = false;
    if (checkItemBool(node, "freshMouseMove")) {
        keyMapNode.freshMouseMove = getItemBool(node, "freshMouseMove");
    }
    if (checkItemBool(node, "forceSwitchOn")) {
        keyMapNode.forceSwitchOn = getItemBool(node, "forceSwitchOn");
    }
    if (checkItemBool(node, "forceSwitchOff")) {
        keyMapNode.forceSwitchOff = getItemBool(node, "forceSwitchOff");
    }
    if (checkItemBool(node, "switchMap")) {
        keyMapNode.switchMap = getItemBool(node, "switchMap");
    }
    if (checkItemBool(node, "focusOn") && checkItemPos(node, "focusPos")) {
        keyMapNode.focusPos = getItemPos(node, "focusPos");
        keyMapNode.focusOn = getItemBool(node, "focusOn");
    }
}

void KeyMapParser::setBoost(const QJsonObject &node, KeyMapNode &keyMapNode)
{
    if (checkItemObject(node, "boost")) {
        QJsonObject boost = node.value("boost").toObject();
        if (!boost.contains("type") || !boost.value("type").isString()) {
            warn() << "json error: boost no find node type";
            return;
        }
        KeyMapType type = getItemKeyMapType(boost, "type");
        if (KMT_CLICK != type) {
            warn() << "json error: boost just support KMT_CLICK";
            return;
        }
        if (!checkItemString(boost, "key")) {
            warn() << "json error: boost node key format error";
            return;
        }
        QPair<ActionType, int> key = getItemKey(boost, "key");
        if (key.first == AT_INVALID) {
            warn() << QString("json error: boost node invalid key: %1").arg(boost.value("key").toString());
            return;
        }
        if (!checkItemDouble(boost, "extendOffset")) {
            warn() << "json error: boost node extendOffset format error";
            return;
        }
        keyMapNode.data.steerWheel.boost.type = key.first;
        keyMapNode.data.steerWheel.boost.key = key.second;
        keyMapNode.data.steerWheel.boost.extendOffset = getItemDouble(boost, "extendOffset");
    }
}

void KeyMapParser::setSteerWheelSwitchMode(const QJsonObject &node, KeyMapNode &keyMapNode)
{
    if (!checkItemString(node, "switchKey"))
        return;
    QPair<ActionType, int> switchKey = getItemKey(node, "switchKey");
    if (switchKey.first == AT_INVALID) {
        warn() << "json error: keyMapNodes node invalid key: " << node.value("switchKey").toString();
        return;
    }
    if (!checkItemPos(node, "leftClickPos")) {
        warn() << "json error: keyMapNodes has error: " << "leftClickPos";
        return;
    }
    if (!checkItemPos(node, "rightClickPos")) {
        warn() << "json error: keyMapNodes has error: " << "rightClickPos";
        return;
    }
    if (!checkItemPos(node, "upClickPos")) {
        warn() << "json error: keyMapNodes has error: " << "upClickPos";
        return;
    }
    if (!checkItemPos(node, "downClickPos")) {
        warn() << "json error: keyMapNodes has error: " << "downClickPos";
        return;
    }
    keyMapNode.data.steerWheel.left.pos = getItemPos(node, "leftClickPos");
    keyMapNode.data.steerWheel.right.pos = getItemPos(node, "rightClickPos");
    keyMapNode.data.steerWheel.up.pos = getItemPos(node, "upClickPos");
    keyMapNode.data.steerWheel.down.pos = getItemPos(node, "downClickPos");
    keyMapNode.data.steerWheel.switchKey = { switchKey.first, switchKey.second };
}

void KeyMapParser::setDualMode(KeyMapNode &node, const QString &dualMode, KeyNode &keyNode, const KeyMapType type)
{
    if (dualMode.contains("accurate")) {
        node.data.dualMode.accurate = keyNode;
        node.data.dualMode.accurateType = type;
    }
    if (dualMode.contains("mouse")) {
        node.data.dualMode.mouse = keyNode;
        node.data.dualMode.mouseType = type;
    }
}
