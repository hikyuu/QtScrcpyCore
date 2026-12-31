#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>

#include "keymapparser.h"

KeyMapParser::KeyMapParser() {}

KeyMapParser::ScriptMetadata KeyMapParser::metadataFromRoot(const QJsonObject &root)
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

KeyMapParser::ScriptMetadata KeyMapParser::parseMetadata(const QString &json)
{
    QJsonParseError jsonError;
    const QJsonDocument jsonDoc = QJsonDocument::fromJson(json.toUtf8(), &jsonError);
    if (jsonError.error != QJsonParseError::NoError || !jsonDoc.isObject()) {
        return ScriptMetadata();
    }
    return metadataFromRoot(jsonDoc.object());
}

KeyMapParser::Result KeyMapParser::parse(const QString &json)
{
    Result result;
    KeyMapParser parser;
    parser.m_warnSink = &result.warnings;
    if (!parser.loadFromJson(json, result.error)) {
        return result;
    }
    parser.m_warnSink = nullptr;
    result.ok = true;
    result.value = parser.m_data;
    qInfo() << "Script updated, current keymap mode:normal, Press ~ key to switch keymap mode";
    return result;
}

bool KeyMapParser::loadFromJson(const QString &json, QString &error)
{
    QJsonParseError jsonError;
    const QJsonDocument jsonDoc = QJsonDocument::fromJson(json.toUtf8(), &jsonError);

    if (jsonError.error != QJsonParseError::NoError) {
        error = QString("json error: %1").arg(jsonError.errorString());
        return false;
    }

    const QJsonObject rootObj = jsonDoc.object();
    m_data.metadata = metadataFromRoot(rootObj);

    if (!checkItemString(rootObj, "switchKey")) {
        error = QString("json error: no find switchKey");
        return false;
    }
    const QPair<ActionType, int> switchKeyValue = getItemKey(rootObj, "switchKey");
    if (switchKeyValue.first == AT_INVALID) {
        error = QString("json error: switchKey invalid");
        return false;
    }
    m_data.switchKey.type = switchKeyValue.first;
    m_data.switchKey.key = switchKeyValue.second;

    if (checkItemBool(rootObj, "customMouseClick")) {
        m_data.customMouseClick = getItemBool(rootObj, "customMouseClick");
    }
    m_data.cursorStyle = checkItemString(rootObj, "cursor") ? getItemString(rootObj, "cursor").trimmed().toLower() : QString();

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

        m_data.mouseMove = settings;
        m_data.hasMouseMove = true;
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
            m_data.nodes.push_back(keyMapNode);
            switch (keyMapNode.type) {
            case KMT_STEER_WHEEL: {
                SteerWheelSettings settings;
                settings.centerPos = keyMapNode.data.steerWheel.centerPos;
                settings.scaleRatio = keyMapNode.data.steerWheel.scaleRatio;
                settings.simulateWheel = keyMapNode.data.steerWheel.simulateWheel;
                settings.keepMove = keyMapNode.data.steerWheel.keepMove;
                settings.fixedStick = keyMapNode.data.steerWheel.fixedStick;
                m_data.steerWheel = settings;
                m_data.hasSteerWheel = true;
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
                m_data.mobaWheel = settings;
                m_data.hasMobaWheel = true;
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
                m_data.mobaAttack = settings;
                m_data.hasMobaAttack = true;
            } break;
            default:
                break;
            }
        }
    }
    return true;
}
