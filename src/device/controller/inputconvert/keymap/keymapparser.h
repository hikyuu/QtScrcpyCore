#ifndef KEYMAPPARSER_H
#define KEYMAPPARSER_H

#include <QDebug>
#include <QJsonObject>
#include <QMetaEnum>
#include <QPair>
#include <QPointF>
#include <QStringList>
#include <initializer_list>
#include <memory>
#include <utility>

#include "keymaptypes.h"

// 键位脚本 JSON → KeyMapData 的解析器。无外部状态：每次 parse 构造独立实例，
// 结构错误整份拒绝（ok=false，error 非空），单节点格式错误跳过该节点并记入 warnings。
class KeyMapParser : public KeyMapTypes
{
public:
    struct Result
    {
        bool ok = false;
        KeyMapData value;
        QStringList warnings;
        QString error;
    };

    // 解析入口。
    static Result parse(const QString &json);

    // 仅读取顶层元数据、不解析键位节点；供 UI 扫描脚本与自动切换共用。
    static ScriptMetadata parseMetadata(const QString &json);

private:
    KeyMapParser();

    static ScriptMetadata metadataFromRoot(const QJsonObject &root);
    bool loadFromJson(const QString &json, QString &error);

    // 流式收集单节点警告：析构时写入 m_warnSink 并转发到 qWarning
    class WarnStream
    {
    public:
        explicit WarnStream(QStringList *sink)
            : m_sink(sink), m_text(new QString()), m_debug(new QDebug(m_text.get()))
        {
        }
        WarnStream(WarnStream &&other) Q_DECL_NOEXCEPT
            : m_sink(other.m_sink), m_text(std::move(other.m_text)), m_debug(std::move(other.m_debug))
        {
            other.m_sink = nullptr;
        }
        ~WarnStream()
        {
            if (!m_debug) {
                return;
            }
            m_debug.reset();
            if (!m_text->isEmpty()) {
                if (m_sink) {
                    m_sink->append(*m_text);
                }
                qWarning().noquote() << *m_text;
            }
        }

        template <typename T>
        WarnStream &operator<<(T value)
        {
            *m_debug << value;
            return *this;
        }

    private:
        Q_DISABLE_COPY(WarnStream)
        QStringList *m_sink;
        std::shared_ptr<QString> m_text;
        std::shared_ptr<QDebug> m_debug;
    };

    WarnStream warn()
    {
        return WarnStream(m_warnSink);
    }

    // safe check for base
    bool checkItemString(const QJsonObject &node, const QString &name);
    bool checkItemDouble(const QJsonObject &node, const QString &name);
    bool checkItemBool(const QJsonObject &node, const QString &name);
    bool checkItemObject(const QJsonObject &node, const QString &name);
    bool checkItemPos(const QJsonObject &node, const QString &name);

    // safe check for KeyMapNode
    bool checkForClick(const QJsonObject &node);
    bool checkForClickMulti(const QJsonObject &node);
    bool checkForDelayClickNode(const QJsonObject &node);
    bool checkForClickTwice(const QJsonObject &node);
    bool checkForSteerWhell(const QJsonObject &node);
    bool checkForDrag(const QJsonObject &node);
    bool checkForAndroidKey(const QJsonObject &node);
    bool checkForRotaryTable(const QJsonObject &node);
    bool checkForDualMode(const QJsonObject &node);

    // get keymap from json object
    QString getItemString(const QJsonObject &node, const QString &name);
    double getItemDouble(const QJsonObject &node, const QString &name);
    bool getItemBool(const QJsonObject &node, const QString &name);
    QJsonObject getItemObject(const QJsonObject &node, const QString &name);
    QPointF getItemPos(const QJsonObject &node, const QString &name);
    QPair<ActionType, int> getItemKey(const QJsonObject &node, const QString &name);
    KeyMapType getItemKeyMapType(const QJsonObject &node, const QString &name);

    void setSteerWheelSwitchMode(const QJsonObject &node, KeyMapNode &keyMapNode);

    void setClickMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode);
    void setCommonProperties(const QJsonObject &node, KeyMapNode &keyMapNode);
    void setClickTwiceMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode);
    void setClickMultiMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode);
    void setSteerWheelMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type);
    void setDragMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, QString dualMode);
    void setAndroidKeyMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, QString string);
    void setRotaryTableMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, QString dualMode);
    void setDualModeMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type);
    void setKeyMapNode(const QJsonObject &node, KeyMapNode &keyMapNode, const QString &dualMode);
    static void setDualMode(KeyMapNode &node, const QString &dualMode, KeyNode &keyNode, KeyMapType type);
    void setPressReleaseMapNode(KeyMapNode &node, const QJsonObject &object, KeyMapType type, const QString &dualMode);
    bool checkForPressRelease(const QJsonObject &node);

    bool checkForMobaWheel(const QJsonObject &node);

    void setMobaWheelMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type);

    void setMobaSkillMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, KeyMapType type);

    bool checkForMobaSkill(const QJsonObject &node);
    bool parseModifierMask(const QJsonObject &node, const QString &name, int &mask);

    void setBurstClickMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, KeyMapType type);

    bool checkForBurstClick(const QJsonObject &node);

    void setMobaAttackMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, KeyMapType type);

    bool checkForMobaAttack(const QJsonObject &node);

    void setBoost(const QJsonObject &node, KeyMapNode &keyMapNode);

private:
    KeyMapData m_data;

    QMetaEnum m_metaEnumKey = QMetaEnum::fromType<Qt::Key>();
    QMetaEnum m_metaEnumMouseButtons = QMetaEnum::fromType<Qt::MouseButtons>();
    QMetaEnum m_metaEnumKeyMapType = QMetaEnum::fromType<KeyMapType>();

    // non-null only while parse() collects warnings
    QStringList *m_warnSink = nullptr;
};

#endif // KEYMAPPARSER_H
