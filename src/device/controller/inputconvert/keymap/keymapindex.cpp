#include <QDebug>
#include <QKeySequence>

#include "keymapindex.h"

namespace {

void appendWarning(QStringList *warnings, const QString &text)
{
    if (warnings) {
        warnings->append(text);
    }
    qWarning().noquote() << text;
}

} // namespace

KeyMapIndex::KeyMapIndex() {}

void KeyMapIndex::build(const QVector<KeyMapTypes::KeyMapNode> &nodes, QStringList *warnings)
{
    m_rmapKey.clear();
    m_rmapMouse.clear();
    m_rmapQuickCastKey.clear();
    for (int i = 0; i < nodes.size(); ++i) {
        const KeyMapTypes::KeyMapNode &node = nodes.at(i);
        const auto insertKey = [this, i](const KeyMapTypes::KeyNode &keyNode) {
            QMultiHash<int, int> &map = keyNode.type == KeyMapTypes::AT_KEY ? m_rmapKey : m_rmapMouse;
            map.insert(keyNode.key, i);
        };
        switch (node.type) {
        case KeyMapTypes::KMT_CLICK: {
            insertKey(node.data.click.keyNode);
        } break;
        case KeyMapTypes::KMT_CLICK_TWICE: {
            insertKey(node.data.clickTwice.keyNode);
        } break;
        case KeyMapTypes::KMT_CLICK_MULTI: {
            insertKey(node.data.clickMulti.keyNode);
        } break;
        case KeyMapTypes::KMT_STEER_WHEEL: {
            insertKey(node.data.steerWheel.left);
            insertKey(node.data.steerWheel.right);
            insertKey(node.data.steerWheel.up);
            insertKey(node.data.steerWheel.down);
            insertKey(node.data.steerWheel.switchKey);
            insertKey(node.data.steerWheel.fixedKey);
            insertKey(node.data.steerWheel.boost);
        } break;
        case KeyMapTypes::KMT_DRAG: {
            insertKey(node.data.drag.keyNode);
        } break;
        case KeyMapTypes::KMT_ANDROID_KEY: {
            insertKey(node.data.androidKey.keyNode);
        } break;
        case KeyMapTypes::KMT_ROTARY_TABLE: {
            insertKey(node.data.rotaryTable.keyNode);
        } break;
        case KeyMapTypes::KMT_DUAL_MODE: {
            insertKey(node.data.dualMode.accurate);
        } break;
        case KeyMapTypes::KMT_PRESS_RELEASE: {
            insertKey(node.data.pressRelease.keyNode);
        } break;
        case KeyMapTypes::KMT_MOBA_WHEEL: {
            insertKey(node.data.mobaWheel.keyNode);
            insertKey(node.data.mobaWheel.cancelSkill);
            if (node.data.mobaWheel.mouseMode == KeyMapTypes::MobaWheelMouseMode::Toggle) {
                if (node.data.mobaWheel.releaseKey.type != KeyMapTypes::AT_INVALID) {
                    insertKey(node.data.mobaWheel.releaseKey);
                }
                if (node.data.mobaWheel.latchKey.type != KeyMapTypes::AT_INVALID) {
                    insertKey(node.data.mobaWheel.latchKey);
                }
            }
        } break;
        case KeyMapTypes::KMT_MOBA_SKILL: {
            insertKey(node.data.mobaSkill.keyNode);
        } break;
        case KeyMapTypes::KMT_BURST_CLICK: {
            insertKey(node.data.burstClick.keyNode);
        } break;
        case KeyMapTypes::KMT_MOBA_ATTACK: {
            insertKey(node.data.mobaAttack.keyNode);
        } break;
        default:
            break;
        }
    }
    // 快速施法组合键使用独立索引，精确匹配修饰掩码，不干扰普通按键的回退顺序
    for (int i = 0; i < nodes.size(); ++i) {
        const KeyMapTypes::KeyMapNode &node = nodes.at(i);
        if (node.type != KeyMapTypes::KMT_MOBA_SKILL) {
            continue;
        }
        const KeyMapTypes::KeyNode &quickCastKey = node.data.mobaSkill.quickCastKeyNode;
        if (quickCastKey.type != KeyMapTypes::AT_KEY) {
            continue;
        }
        if (m_rmapQuickCastKey.contains(quickCastKey.key) || m_rmapKey.contains(quickCastKey.key)) {
            QString message;
            QDebug(&message) << "json error: KMT_MOBA_SKILL duplicate quickCastKey:" << QKeySequence(quickCastKey.key).toString() << ", ignored";
            appendWarning(warnings, message);
            continue;
        }
        m_rmapQuickCastKey.insert(quickCastKey.key, i);
    }
}

const KeyMapTypes::KeyMapNode *KeyMapIndex::nodeForKey(const QVector<KeyMapTypes::KeyMapNode> &nodes, int key) const
{
    const int index = m_rmapKey.value(key, -1);
    return index >= 0 ? &nodes.at(index) : nullptr;
}

const KeyMapTypes::KeyMapNode *KeyMapIndex::nodeForMouseButton(const QVector<KeyMapTypes::KeyMapNode> &nodes, int button) const
{
    const int index = m_rmapMouse.value(button, -1);
    return index >= 0 ? &nodes.at(index) : nullptr;
}

const KeyMapTypes::KeyMapNode *KeyMapIndex::bindingForKey(const QVector<KeyMapTypes::KeyMapNode> &nodes, int key, Qt::KeyboardModifiers modifiers) const
{
    if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt) {
        return nodeForKey(nodes, key);
    }
    if (modifiers & Qt::ControlModifier) {
        if (const KeyMapTypes::KeyMapNode *node = nodeForKey(nodes, key + Qt::ControlModifier)) {
            return node;
        }
    }
    if (modifiers & Qt::ShiftModifier) {
        if (const KeyMapTypes::KeyMapNode *node = nodeForKey(nodes, key + Qt::ShiftModifier)) {
            return node;
        }
    }
    if (modifiers & Qt::AltModifier) {
        if (const KeyMapTypes::KeyMapNode *node = nodeForKey(nodes, key + Qt::AltModifier)) {
            return node;
        }
    }
    return nodeForKey(nodes, key);
}

const KeyMapTypes::KeyMapNode *KeyMapIndex::quickCastNodeForKey(const QVector<KeyMapTypes::KeyMapNode> &nodes, int key, Qt::KeyboardModifiers modifiers) const
{
    const int index = m_rmapQuickCastKey.value(bindingKey(key, modifiers), -1);
    return index >= 0 ? &nodes.at(index) : nullptr;
}

int KeyMapIndex::modifierMask(Qt::KeyboardModifiers modifiers)
{
    int mask = 0;
    if (modifiers & Qt::ControlModifier) {
        mask |= static_cast<int>(Qt::ControlModifier);
    }
    if (modifiers & Qt::ShiftModifier) {
        mask |= static_cast<int>(Qt::ShiftModifier);
    }
    if (modifiers & Qt::AltModifier) {
        mask |= static_cast<int>(Qt::AltModifier);
    }
    return mask;
}

int KeyMapIndex::bindingKey(int key, Qt::KeyboardModifiers modifiers)
{
    return key + modifierMask(modifiers);
}

QVector<const KeyMapTypes::KeyMapNode *> KeyMapIndex::nodesOfType(const QVector<KeyMapTypes::KeyMapNode> &nodes, KeyMapTypes::KeyMapType type)
{
    QVector<const KeyMapTypes::KeyMapNode *> filtered;
    for (const KeyMapTypes::KeyMapNode &node : nodes) {
        if (node.type == type) {
            filtered.append(&node);
        }
    }
    return filtered;
}
