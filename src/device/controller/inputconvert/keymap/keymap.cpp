#include "keymap.h"
#include "keymapparser.h"

KeyMap::KeyMap() {}

KeyMap::KeyMap(const KeyMapData &data, QStringList *warnings)
    : m_data(data)
{
    m_index.build(m_data.nodes, warnings);
}

KeyMap::ParseResult KeyMap::parse(const QString &json)
{
    ParseResult result;
    const KeyMapParser::Result parsed = KeyMapParser::parse(json);
    result.ok = parsed.ok;
    result.warnings = parsed.warnings;
    result.error = parsed.error;
    if (parsed.ok) {
        result.keyMap = KeyMap(parsed.value, &result.warnings);
    }
    return result;
}

KeyMap::ScriptMetadata KeyMap::parseMetadata(const QString &json)
{
    return KeyMapParser::parseMetadata(json);
}

KeyMap::KeyNode KeyMap::switchKey() const
{
    return m_data.switchKey;
}

bool KeyMap::customMouseClick() const
{
    return m_data.customMouseClick;
}

QString KeyMap::cursorStyle() const
{
    return m_data.cursorStyle;
}

const KeyMap::MouseMoveSettings *KeyMap::mouseMove() const
{
    return m_data.hasMouseMove ? &m_data.mouseMove : nullptr;
}

const KeyMap::SteerWheelSettings *KeyMap::steerWheel() const
{
    return m_data.hasSteerWheel ? &m_data.steerWheel : nullptr;
}

const KeyMap::MobaWheelSettings *KeyMap::mobaWheel() const
{
    return m_data.hasMobaWheel ? &m_data.mobaWheel : nullptr;
}

const KeyMap::MobaAttackSettings *KeyMap::mobaAttack() const
{
    return m_data.hasMobaAttack ? &m_data.mobaAttack : nullptr;
}

bool KeyMap::moba() const
{
    return m_data.metadata.moba || m_data.hasMobaWheel || m_data.hasMobaAttack;
}

const QStringList &KeyMap::packages() const
{
    return m_data.metadata.packages;
}

const KeyMap::KeyMapNode *KeyMap::nodeForKey(int key) const
{
    return m_index.nodeForKey(m_data.nodes, key);
}

const KeyMap::KeyMapNode *KeyMap::nodeForMouseButton(int button) const
{
    return m_index.nodeForMouseButton(m_data.nodes, button);
}

const KeyMap::KeyMapNode *KeyMap::bindingForKey(int key, Qt::KeyboardModifiers modifiers) const
{
    return m_index.bindingForKey(m_data.nodes, key, modifiers);
}

const KeyMap::KeyMapNode *KeyMap::quickCastNodeForKey(int key, Qt::KeyboardModifiers modifiers) const
{
    return m_index.quickCastNodeForKey(m_data.nodes, key, modifiers);
}

int KeyMap::modifierMask(Qt::KeyboardModifiers modifiers)
{
    return KeyMapIndex::modifierMask(modifiers);
}

int KeyMap::bindingKey(int key, Qt::KeyboardModifiers modifiers)
{
    return KeyMapIndex::bindingKey(key, modifiers);
}

QVector<const KeyMap::KeyMapNode *> KeyMap::nodesOfType(KeyMapType type) const
{
    return KeyMapIndex::nodesOfType(m_data.nodes, type);
}
