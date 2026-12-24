#include <QActionEvent>
#include <QCoreApplication>
#include <QDataStream>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>

#include <QMetaEnum>

#include "keymap.h"

KeyMap::KeyMap() {}

KeyMap::ScriptMetadata KeyMap::metadataFromRoot(const QJsonObject &root)
{
    ScriptMetadata metadata;
    metadata.moba = root.value(QStringLiteral("moba")).toBool(false);
    const QJsonValue packagesValue = root.value(QStringLiteral("packages"));
    if (packagesValue.isArray()) {
        const QJsonArray packages = packagesValue.toArray();
        for (const QJsonValue &item : packages) {
            if (item.isString()) {
                metadata.packages.append(item.toString());
            }
        }
    } else if (packagesValue.isString()) {
        metadata.packages.append(packagesValue.toString());
    }
    return metadata;
}

KeyMap::ScriptMetadata KeyMap::parseMetadata(const QString &json)
{
    QJsonParseError jsonError;
    const QJsonDocument jsonDoc = QJsonDocument::fromJson(json.toUtf8(), &jsonError);
    if (jsonError.error != QJsonParseError::NoError || !jsonDoc.isObject()) {
        return ScriptMetadata();
    }
    return metadataFromRoot(jsonDoc.object());
}

KeyMap::ParseResult KeyMap::parse(const QString &json)
{
    ParseResult result;
    KeyMap parsed;
    parsed.m_warnSink = &result.warnings;
    if (!parsed.loadFromJson(json, result.error)) {
        return result;
    }
    parsed.m_warnSink = nullptr;
    result.ok = true;
    result.keyMap = parsed;
    qInfo() << "Script updated, current keymap mode:normal, Press ~ key to switch keymap mode";
    return result;
}

bool KeyMap::loadFromJson(const QString &json, QString &error)
{
    QJsonParseError jsonError;
    const QJsonDocument jsonDoc = QJsonDocument::fromJson(json.toUtf8(), &jsonError);

    if (jsonError.error != QJsonParseError::NoError) {
        error = QString("json error: %1").arg(jsonError.errorString());
        return false;
    }

    const QJsonObject rootObj = jsonDoc.object();
    m_metadata = metadataFromRoot(rootObj);

    if (!checkItemString(rootObj, "switchKey")) {
        error = QString("json error: no find switchKey");
        return false;
    }
    const QPair<ActionType, int> switchKeyValue = getItemKey(rootObj, "switchKey");
    if (switchKeyValue.first == AT_INVALID) {
        error = QString("json error: switchKey invalid");
        return false;
    }
    m_switchKey.type = switchKeyValue.first;
    m_switchKey.key = switchKeyValue.second;

    if (checkItemBool(rootObj, "customMouseClick")) {
        m_customMouseClick = getItemBool(rootObj, "customMouseClick");
    }
    m_cursorStyle = checkItemString(rootObj, "cursor") ? getItemString(rootObj, "cursor").trimmed().toLower() : QString();

    // mouseMoveMap
    if (checkItemObject(rootObj, "mouseMoveMap")) {
        const QJsonObject mouseMoveMap = getItemObject(rootObj, "mouseMoveMap");
        MouseMoveSettings settings;
        bool have_speedRatio = false;

        // General speedRatio (for backwards compatibility)
        if (checkItemDouble(mouseMoveMap, "speedRatio")) {
            float ratio = static_cast<float>(getItemDouble(mouseMoveMap, "speedRatio"));
            settings.speedRatio.setX(ratio);
            settings.speedRatio.setY(ratio / 2.25f); // Phone screens are often FHD+
            have_speedRatio = true;
        }

        // Individual X Ratio
        if (checkItemDouble(mouseMoveMap, "speedRatioX")) {
            settings.speedRatio.setX(static_cast<float>(getItemDouble(mouseMoveMap, "speedRatioX")));
            have_speedRatio = true;
        }

        // Individual Y Ratio
        if (checkItemDouble(mouseMoveMap, "speedRatioY")) {
            settings.speedRatio.setY(static_cast<float>(getItemDouble(mouseMoveMap, "speedRatioY")));
            have_speedRatio = true;
        }

        if (!have_speedRatio) {
            error = QString("json error: speedRatio setting is missing in mouseMoveMap!");
            return false;
        }

        // Sanity check: No ratio must be lower than 0.001
        if ((settings.speedRatio.x() < 0.001f) || (settings.speedRatio.y() < 0.001f)) {
            error = QString("json error: Minimum speedRatio is 0.001");
            return false;
        }

        if (!checkItemObject(mouseMoveMap, "startPos")) {
            error = QString("json error: mouseMoveMap on find startPos");
            return false;
        }
        const QJsonObject startPos = mouseMoveMap.value("startPos").toObject();
        if (checkItemDouble(startPos, "x")) {
            settings.startPos.setX(getItemDouble(startPos, "x"));
        }
        if (checkItemDouble(startPos, "y")) {
            settings.startPos.setY(getItemDouble(startPos, "y"));
        }

        m_mouseMove = settings;
        m_hasMouseMove = true;
        qDebug() << "mouseMoveMap loaded, success!";
    }

    // keyMapNodes
    if (rootObj.contains("keyMapNodes") && rootObj.value("keyMapNodes").isArray()) {
        const QJsonArray keyMapNodes = rootObj.value("keyMapNodes").toArray();
        const int size = keyMapNodes.size();
        for (int i = 0; i < size; i++) {
            if (!keyMapNodes.at(i).isObject()) {
                error = QString("json error: keyMapNodes node must be json object");
                return false;
            }
            const QJsonObject node = keyMapNodes.at(i).toObject();
            if (!node.contains("type") || !node.value("type").isString()) {
                error = QString("json error: keyMapNodes no find node type");
                return false;
            }
            KeyMapNode keyMapNode{};
            setKeyMapNode(node, keyMapNode, false);
            if (keyMapNode.type == KMT_INVALID) {
                continue;
            }
            m_nodes.push_back(keyMapNode);
            switch (keyMapNode.type) {
            case KMT_STEER_WHEEL: {
                SteerWheelSettings settings;
                settings.centerPos = keyMapNode.data.steerWheel.centerPos;
                settings.scaleRatio = keyMapNode.data.steerWheel.scaleRatio;
                settings.simulateWheel = keyMapNode.data.steerWheel.simulateWheel;
                settings.keepMove = keyMapNode.data.steerWheel.keepMove;
                settings.fixedStick = keyMapNode.data.steerWheel.fixedStick;
                m_steerWheel = settings;
                m_hasSteerWheel = true;
            } break;
            case KMT_MOBA_WHEEL: {
                MobaWheelSettings settings;
                settings.keyNode = keyMapNode.data.mobaWheel.keyNode;
                settings.cancelSkill = keyMapNode.data.mobaWheel.cancelSkill;
                settings.releaseKey = keyMapNode.data.mobaWheel.releaseKey;
                settings.latchKey = keyMapNode.data.mobaWheel.latchKey;
                settings.centerPos = keyMapNode.data.mobaWheel.centerPos;
                settings.wheelPos = keyMapNode.data.mobaWheel.wheelPos;
                settings.speedRatio = keyMapNode.data.mobaWheel.speedRatio;
                settings.skillOffset = keyMapNode.data.mobaWheel.skillOffset;
                settings.mouseMode = keyMapNode.data.mobaWheel.mouseMode;
                settings.directionCombineDelayMs = keyMapNode.data.mobaWheel.directionCombineDelayMs;
                m_mobaWheel = settings;
                m_hasMobaWheel = true;
            } break;
            case KMT_MOBA_ATTACK: {
                MobaAttackSettings settings;
                settings.keyNode = keyMapNode.data.mobaAttack.keyNode;
                settings.directionKey = keyMapNode.data.mobaAttack.directionKey;
                settings.attackPos = keyMapNode.data.mobaAttack.attackPos;
                settings.minionPos = keyMapNode.data.mobaAttack.minionPos;
                settings.towerPos = keyMapNode.data.mobaAttack.towerPos;
                settings.rate = keyMapNode.data.mobaAttack.rate;
                settings.skillRatio = keyMapNode.data.mobaAttack.skillRatio;
                m_mobaAttack = settings;
                m_hasMobaAttack = true;
            } break;
            default:
                break;
            }
        }
    }
    // reverse map must be built once m_nodes is stable
    makeReverseMap();
    return true;
}

void KeyMap::setKeyMapNode(const QJsonObject &node, KeyMapNode &keyMapNode, const QString &dualMode)
{
    KeyMap::KeyMapType type = getItemKeyMapType(node, "type");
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

void KeyMap::setPressReleaseMapNode(KeyMap::KeyMapNode &keyMapNode, const QJsonObject &node, KeyMap::KeyMapType type, const QString &dualMode)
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

void KeyMap::setDualModeMapNode(KeyMap::KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMap::KeyMapType &type)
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

void KeyMap::setRotaryTableMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString dualMode)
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
void KeyMap::setAndroidKeyMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString string)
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
void KeyMap::setDragMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString dualMode)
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
void KeyMap::setSteerWheelMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type)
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
void KeyMap::setClickMultiMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode)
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
void KeyMap::setClickTwiceMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode)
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

void KeyMap::setClickMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode)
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

void KeyMap::setCommonProperties(const QJsonObject &node, KeyMap::KeyMapNode &keyMapNode)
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

void KeyMap::setBoost(const QJsonObject &node, KeyMap::KeyMapNode &keyMapNode)
{
    if (checkItemObject(node, "boost")) {
        QJsonObject boost = node.value("boost").toObject();
        if (!boost.contains("type") || !boost.value("type").isString()) {
            warn() << "json error: boost no find node type";
            return;
        }
        KeyMap::KeyMapType type = getItemKeyMapType(boost, "type");
        if (KeyMap::KMT_CLICK != type) {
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

void KeyMap::setSteerWheelSwitchMode(const QJsonObject &node, KeyMap::KeyMapNode &keyMapNode)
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

KeyMap::KeyNode KeyMap::switchKey() const
{
    return m_switchKey;
}

bool KeyMap::customMouseClick() const
{
    return m_customMouseClick;
}

QString KeyMap::cursorStyle() const
{
    return m_cursorStyle;
}

const KeyMap::MouseMoveSettings *KeyMap::mouseMove() const
{
    return m_hasMouseMove ? &m_mouseMove : nullptr;
}

const KeyMap::SteerWheelSettings *KeyMap::steerWheel() const
{
    return m_hasSteerWheel ? &m_steerWheel : nullptr;
}

const KeyMap::MobaWheelSettings *KeyMap::mobaWheel() const
{
    return m_hasMobaWheel ? &m_mobaWheel : nullptr;
}

const KeyMap::MobaAttackSettings *KeyMap::mobaAttack() const
{
    return m_hasMobaAttack ? &m_mobaAttack : nullptr;
}

bool KeyMap::moba() const
{
    return m_metadata.moba || m_hasMobaWheel || m_hasMobaAttack;
}

const QStringList &KeyMap::packages() const
{
    return m_metadata.packages;
}

const KeyMap::KeyMapNode *KeyMap::nodeForKey(int key) const
{
    const int index = m_rmapKey.value(key, -1);
    return index >= 0 ? &m_nodes.at(index) : nullptr;
}

const KeyMap::KeyMapNode *KeyMap::nodeForMouseButton(int button) const
{
    const int index = m_rmapMouse.value(button, -1);
    return index >= 0 ? &m_nodes.at(index) : nullptr;
}

const KeyMap::KeyMapNode *KeyMap::bindingForKey(int key, Qt::KeyboardModifiers modifiers) const
{
    if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt) {
        return nodeForKey(key);
    }
    if (modifiers & Qt::ControlModifier) {
        if (const KeyMapNode *node = nodeForKey(key + Qt::ControlModifier)) {
            return node;
        }
    }
    if (modifiers & Qt::ShiftModifier) {
        if (const KeyMapNode *node = nodeForKey(key + Qt::ShiftModifier)) {
            return node;
        }
    }
    if (modifiers & Qt::AltModifier) {
        if (const KeyMapNode *node = nodeForKey(key + Qt::AltModifier)) {
            return node;
        }
    }
    return nodeForKey(key);
}

QVector<const KeyMap::KeyMapNode *> KeyMap::nodesOfType(KeyMapType type) const
{
    QVector<const KeyMapNode *> filtered;
    for (const KeyMapNode &node : m_nodes) {
        if (node.type == type) {
            filtered.append(&node);
        }
    }
    return filtered;
}

void KeyMap::makeReverseMap()
{
    m_rmapKey.clear();
    m_rmapMouse.clear();
    for (int i = 0; i < m_nodes.size(); ++i) {
        const KeyMapNode &node = m_nodes.at(i);
        const auto insertKey = [this, i](const KeyNode &keyNode) {
            QMultiHash<int, int> &map = keyNode.type == AT_KEY ? m_rmapKey : m_rmapMouse;
            map.insert(keyNode.key, i);
        };
        switch (node.type) {
        case KMT_CLICK: {
            insertKey(node.data.click.keyNode);
        } break;
        case KMT_CLICK_TWICE: {
            insertKey(node.data.clickTwice.keyNode);
        } break;
        case KMT_CLICK_MULTI: {
            insertKey(node.data.clickMulti.keyNode);
        } break;
        case KMT_STEER_WHEEL: {
            insertKey(node.data.steerWheel.left);
            insertKey(node.data.steerWheel.right);
            insertKey(node.data.steerWheel.up);
            insertKey(node.data.steerWheel.down);
            insertKey(node.data.steerWheel.switchKey);
            insertKey(node.data.steerWheel.fixedKey);
            insertKey(node.data.steerWheel.boost);
        } break;
        case KMT_DRAG: {
            insertKey(node.data.drag.keyNode);
        } break;
        case KMT_ANDROID_KEY: {
            insertKey(node.data.androidKey.keyNode);
        } break;
        case KMT_ROTARY_TABLE: {
            insertKey(node.data.rotaryTable.keyNode);
        } break;
        case KMT_DUAL_MODE: {
            insertKey(node.data.dualMode.accurate);
        } break;
        case KMT_PRESS_RELEASE: {
            insertKey(node.data.pressRelease.keyNode);
        } break;
        case KMT_MOBA_WHEEL: {
            insertKey(node.data.mobaWheel.keyNode);
            insertKey(node.data.mobaWheel.cancelSkill);
            if (node.data.mobaWheel.mouseMode == MobaWheelMouseMode::Toggle) {
                if (node.data.mobaWheel.releaseKey.type != AT_INVALID) {
                    insertKey(node.data.mobaWheel.releaseKey);
                }
                if (node.data.mobaWheel.latchKey.type != AT_INVALID) {
                    insertKey(node.data.mobaWheel.latchKey);
                }
            }
        } break;
        case KMT_MOBA_SKILL: {
            insertKey(node.data.mobaSkill.keyNode);
        } break;
        case KMT_BURST_CLICK: {
            insertKey(node.data.burstClick.keyNode);
        } break;
        case KMT_MOBA_ATTACK: {
            insertKey(node.data.mobaAttack.keyNode);
        } break;
        default:
            break;
        }
    }
}

QString KeyMap::getItemString(const QJsonObject &node, const QString &name)
{
    return node.value(name).toString();
}

double KeyMap::getItemDouble(const QJsonObject &node, const QString &name)
{
    return node.value(name).toDouble();
}

bool KeyMap::getItemBool(const QJsonObject &node, const QString &name)
{
    return node.value(name).toBool(false);
}

QJsonObject KeyMap::getItemObject(const QJsonObject &node, const QString &name)
{
    return node.value(name).toObject();
}

QPointF KeyMap::getItemPos(const QJsonObject &node, const QString &name)
{
    QJsonObject pos = node.value(name).toObject();
    return QPointF(pos.value("x").toDouble(), pos.value("y").toDouble());
}

QPair<KeyMap::ActionType, int> KeyMap::getItemKey(const QJsonObject &node, const QString &name)
{
    QString value = getItemString(node, name);
    int key = m_metaEnumKey.keyToValue(value.toStdString().c_str());
    int btn = m_metaEnumMouseButtons.keyToValue(value.toStdString().c_str());
    if (key == -1 && btn == -1) {
        return { AT_INVALID, -1 };
    } else if (key != -1) {
        return { AT_KEY, key };
    } else {
        return { AT_MOUSE, btn };
    }
}

KeyMap::KeyMapType KeyMap::getItemKeyMapType(const QJsonObject &node, const QString &name)
{
    QString value = getItemString(node, name);
    return static_cast<KeyMap::KeyMapType>(m_metaEnumKeyMapType.keyToValue(value.toStdString().c_str()));
}

bool KeyMap::checkItemString(const QJsonObject &node, const QString &name)
{
    return node.contains(name) && node.value(name).isString();
}

bool KeyMap::checkItemDouble(const QJsonObject &node, const QString &name)
{
    return node.contains(name) && node.value(name).isDouble();
}

bool KeyMap::checkItemBool(const QJsonObject &node, const QString &name)
{
    return node.contains(name) && node.value(name).isBool();
}

bool KeyMap::checkItemObject(const QJsonObject &node, const QString &name)
{
    return node.contains(name) && node.value(name).isObject();
}

bool KeyMap::checkItemPos(const QJsonObject &node, const QString &name)
{
    if (node.contains(name) && node.value(name).isObject()) {
        QJsonObject pos = node.value(name).toObject();
        return pos.contains("x") && pos.value("x").isDouble() && pos.contains("y") && pos.value("y").isDouble();
    }
    return false;
}

bool KeyMap::checkForClick(const QJsonObject &node)
{
    return checkForClickTwice(node);
}

bool KeyMap::checkForClickMulti(const QJsonObject &node)
{
    bool ret = true;

    if (!node.contains("clickNodes") || !node.value("clickNodes").isArray()) {
        warn() << "json error: no find clickNodes";
        return false;
    }

    QJsonArray clickNodes = node.value("clickNodes").toArray();
    QJsonObject clickNode;
    int size = clickNodes.size();
    if (0 == size) {
        warn() << "json error: clickNodes is empty";
        return false;
    }

    for (int i = 0; i < size; i++) {
        if (!clickNodes.at(i).isObject()) {
            warn() << "json error: clickNodes node must be json object";
            ret = false;
            break;
        }

        clickNode = clickNodes.at(i).toObject();
        if (!checkForDelayClickNode(clickNode)) {
            ret = false;
            break;
        }
    }

    return ret;
}

bool KeyMap::checkForDelayClickNode(const QJsonObject &node)
{
    return checkItemPos(node, "pos") && checkItemDouble(node, "delay");
}

bool KeyMap::checkForClickTwice(const QJsonObject &node)
{
    return checkItemString(node, "key") && checkItemPos(node, "pos");
}

bool KeyMap::checkForAndroidKey(const QJsonObject &node)
{
    return checkItemString(node, "key") && checkItemDouble(node, "androidKey");
}

bool KeyMap::checkForSteerWhell(const QJsonObject &node)
{
    return checkItemString(node, "leftKey") && checkItemString(node, "rightKey") && checkItemString(node, "upKey") && checkItemString(node, "downKey")
           && checkItemDouble(node, "leftOffset") && checkItemDouble(node, "rightOffset") && checkItemDouble(node, "upOffset")
           && checkItemDouble(node, "downOffset") && checkItemPos(node, "centerPos");
}

bool KeyMap::checkForDrag(const QJsonObject &node)
{
    return checkItemString(node, "key") && checkItemPos(node, "startPos") && checkItemPos(node, "endPos");
}

bool KeyMap::checkForRotaryTable(const QJsonObject &node)
{
    return checkItemString(node, "key") && checkItemPos(node, "pos");
}

bool KeyMap::checkForDualMode(const QJsonObject &node)
{
    return checkItemString(node, "key") && checkItemObject(node, "accurate") && checkItemObject(node, "mouse");
}
void KeyMap::setDualMode(KeyMapNode &node, const QString &dualMode, KeyNode &keyNode, const KeyMapType type)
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
bool KeyMap::checkForPressRelease(const QJsonObject &node)
{
    return checkItemString(node, "key") && checkItemPos(node, "pressPos") && checkItemPos(node, "releasePos");
}

bool KeyMap::checkForMobaWheel(const QJsonObject &node)
{
    return checkItemPos(node, "characterCenterPos") && checkItemDouble(node, "speedRatio")
           && checkItemPos(node, "wheelCenterPos") && checkItemDouble(node, "skillOffset") && checkItemString(node, "skillCancelKey")
           && checkItemPos(node, "skillCancelPos");
}

void KeyMap::setMobaWheelMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type)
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

void KeyMap::setMobaSkillMapNode(KeyMap::KeyMapNode &keyMapNode, const QJsonObject &node, KeyMap::KeyMapType type)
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
}

bool KeyMap::checkForMobaSkill(const QJsonObject &node)
{
    // speedRatio 和 skillRatio 是可选的
    return checkItemString(node, "key") && checkItemPos(node, "pos");
}

void KeyMap::setBurstClickMapNode(KeyMap::KeyMapNode &keyMapNode, const QJsonObject &node, KeyMap::KeyMapType type)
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

bool KeyMap::checkForBurstClick(const QJsonObject &node)
{
    return checkItemString(node, "key") && checkItemPos(node, "pos") && checkItemDouble(node, "rate");
}

void KeyMap::setMobaAttackMapNode(KeyMap::KeyMapNode &keyMapNode, const QJsonObject &node, KeyMap::KeyMapType type)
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

bool KeyMap::checkForMobaAttack(const QJsonObject &node)
{
    return (checkItemPos(node, "attackPos") || checkItemPos(node, "pos")) && checkItemPos(node, "minionPos")
           && checkItemPos(node, "towerPos");
}
