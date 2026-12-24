#ifndef KEYMAP_H
#define KEYMAP_H

#include <QDebug>
#include <QJsonObject>
#include <QMetaEnum>
#include <QMultiHash>
#include <QObject>
#include <QPair>
#include <QPointF>
#include <QRectF>
#include <QStringList>
#include <QVector>
#include <initializer_list>
#include <memory>
#include <utility>

#include "keycodes.h"

#define MAX_DELAY_CLICK_NODES 50

// 解析后的游戏键位脚本模块。
// 入口：KeyMap::parse(json) → ParseResult；值由 InputConvertGame 持有并整体替换，
// MaskWidget / InputConvertMoba / MobaWheelToggleMode 只通过查询接口读取。
class KeyMap
{
    Q_GADGET

public:
    enum KeyMapType
    {
        KMT_INVALID = -1,
        KMT_CLICK = 0,
        KMT_CLICK_TWICE,
        KMT_CLICK_MULTI,
        KMT_STEER_WHEEL,
        KMT_DRAG,
        KMT_MOUSE_MOVE,
        KMT_ANDROID_KEY,
        KMT_ROTARY_TABLE,
        KMT_DUAL_MODE,
        KMT_PRESS_RELEASE,
        KMT_MOBA_WHEEL,
        KMT_MOBA_SKILL,
        KMT_BURST_CLICK,
        KMT_MOBA_ATTACK // MOBA 普通攻击：默认/小兵/拆塔循环点击 + 鼠标方位映射
    };
    Q_ENUM(KeyMapType)

    enum ActionType
    {
        AT_INVALID = -1,
        AT_KEY = 0,
        AT_MOUSE = 1,
    };
    Q_ENUM(ActionType)

    enum class MobaWheelMouseMode
    {
        Hold = 0,
        Toggle,
    };

    struct DelayClickNode
    {
        int delay = 0;
        QPointF pos = QPointF(0, 0);
        int pressTime = 0;
    };

    struct SecondNode
    {
        //        std::string comment;
        int time = 0;
    };

    struct KeyNode
    {
        ActionType type = AT_INVALID;
        int key = Qt::Key_unknown;
        int modifier = Qt::Key_unknown;
        QPointF pos = QPointF(0, 0);                           // normal key
        QPointF extendPos = QPointF(0, 0);                     // for drag
        double extendOffset = 0.0;                             // for steerWheel
        double radius = 0.0;                                   // for click
        DelayClickNode delayClickNodes[MAX_DELAY_CLICK_NODES]; // for multi clicks
        int delayClickNodesCount = 0;
        AndroidKeycode androidKey = AKEYCODE_UNKNOWN; // for key press
                                                      //        bool repeat = false;
        SecondNode secondNodes[MAX_DELAY_CLICK_NODES];

        //        int secondNodesCount = 0;
        KeyNode(
            ActionType type = AT_INVALID,
            int key = Qt::Key_unknown,
            QPointF pos = QPointF(0, 0),
            QPointF extendPos = QPointF(0, 0),
            double extendOffset = 0.0,
            AndroidKeycode androidKey = AKEYCODE_UNKNOWN)
            : type(type), key(key), pos(pos), extendPos(extendPos), extendOffset(extendOffset), androidKey(androidKey)
        {
        }
    };

    struct KeyMapNode
    {
        KeyMapType type = KMT_INVALID;
        bool switchMap = false;
        bool forceSwitchOn = false;
        bool forceSwitchOff = false;
        bool freshMouseMove = false;
        bool focusOn = false;
        QPointF focusPos = { 0.0, 0.0 };
        union DATA
        {
            struct
            {
                KeyNode keyNode;
            } click;
            struct
            {
                KeyNode keyNode;
            } clickTwice;
            struct
            {
                KeyNode keyNode;
                double pressTime = 0;
            } clickMulti;
            struct
            {
                QPointF centerPos = { 0.0, 0.0 };
                KeyNode left, right, up, down, switchKey, fixedKey;
                KeyNode boost;
                double scaleRatio = 0.6;
                bool simulateWheel = true;
                bool keepMove = false;
                bool fixedStick = false;
            } steerWheel;
            struct
            {
                KeyNode keyNode;
            } drag;
            struct
            {
                QPointF startPos = { 0.0, 0.0 };
                QPointF speedRatio = { 1.0, 1.0 };
            } mouseMove;
            struct
            {
                KeyNode keyNode;
            } androidKey;
            struct
            {
                KeyNode keyNode;
                QPointF speedRatio = { 1.0, 1.0 };
                int delay = 0;
            } rotaryTable;
            struct
            {
                KeyNode accurate;
                KeyMapType accurateType = KMT_INVALID;
                KeyNode mouse;
                KeyMapType mouseType = KMT_INVALID;
            } dualMode;
            struct
            {
                KeyNode keyNode;
                QPointF pressPos = { 0.0, 0.0 };
                QPointF releasePos = { 0.0, 0.0 };
            } pressRelease;
            struct
            {
                KeyNode keyNode;
                KeyNode cancelSkill;
                KeyNode releaseKey;
                KeyNode latchKey;
                QPointF centerPos = { 0.0, 0.0 };
                QPointF wheelPos = { 0.2, 0.75 };
                double speedRatio = 3.0;
                double skillOffset = 1.0;
                MobaWheelMouseMode mouseMode = MobaWheelMouseMode::Hold;
                int directionCombineDelayMs = 100;
            } mobaWheel;
            struct
            {
                KeyNode keyNode;
                double skillRatio = 3.0;
                bool stopMove = false;
                bool quickCast = false;
            } mobaSkill;
            struct
            {
                KeyNode keyNode;
                double rate = 10;
            } burstClick;
            struct
            {
                KeyNode keyNode;              // 普通攻击键，JSON 缺省为鼠标左键
                QPointF attackPos = { 0.0, 0.0 }; // 普通攻击按钮坐标
                QPointF minionPos = { 0.0, 0.0 }; // 小兵按钮坐标（Shift）
                QPointF towerPos = { 0.0, 0.0 };  // 拆塔按钮坐标（Alt）
                double rate = 10;             // 循环点击频率
                double skillRatio = 3.3;      // 鼠标方位映射灵敏度，与技能算法一致
                KeyNode directionKey;         // 鼠标方位映射键，缺省 Space（按住生效）
            } mobaAttack;
            DATA() {}
            ~DATA() {}
        } data;
        KeyMapNode() {}
        ~KeyMapNode() {}
    };

    // 解析后的全局设置；对应节点缺失时查询返回 nullptr。
    struct MouseMoveSettings
    {
        QPointF startPos = QPointF(0.0, 0.0);
        QPointF speedRatio = QPointF(1.0, 1.0);
    };

    struct SteerWheelSettings
    {
        QPointF centerPos = QPointF(0.0, 0.0);
        double scaleRatio = 0.6;
        bool simulateWheel = true;
        bool keepMove = false;
        bool fixedStick = false;
    };

    struct MobaWheelSettings
    {
        KeyNode keyNode;
        KeyNode cancelSkill;
        KeyNode releaseKey;
        KeyNode latchKey;
        QPointF centerPos = QPointF(0.0, 0.0);
        QPointF wheelPos = QPointF(0.2, 0.75);
        double speedRatio = 3.0;
        double skillOffset = 1.0;
        MobaWheelMouseMode mouseMode = MobaWheelMouseMode::Hold;
        int directionCombineDelayMs = 100;
    };

    struct MobaAttackSettings
    {
        KeyNode keyNode;
        KeyNode directionKey;
        QPointF attackPos = QPointF(0.0, 0.0);
        QPointF minionPos = QPointF(0.0, 0.0);
        QPointF towerPos = QPointF(0.0, 0.0);
        double rate = 10;
        double skillRatio = 3.3;
    };

    struct ParseResult;

    // 脚本顶层元数据：moba 标记与应用包名（packages 支持字符串数组或单个字符串）。
    struct ScriptMetadata
    {
        bool moba = false;
        QStringList packages;
    };

    KeyMap();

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
    QVector<const KeyMapNode *> nodesOfType(KeyMapType type) const;

private:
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

    // set up the reverse map from key/event event to node index
    void makeReverseMap();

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

    void setSteerWheelSwitchMode(const QJsonObject &node, KeyMap::KeyMapNode &keyMapNode);

    void setClickMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode);
    void setCommonProperties(const QJsonObject &node, KeyMap::KeyMapNode &keyMapNode);
    void setClickTwiceMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode);
    void setClickMultiMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, const QString &dualMode);
    void setSteerWheelMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type);
    void setDragMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, QString dualMode);
    void setAndroidKeyMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, QString string);
    void setRotaryTableMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type, QString dualMode);
    void setDualModeMapNode(KeyMap::KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMap::KeyMapType &type);
    void setKeyMapNode(const QJsonObject &node, KeyMapNode &keyMapNode, const QString &dualMode);
    static void setDualMode(KeyMapNode &node, const QString &dualMode, KeyNode &keyNode, KeyMapType type);
    void setPressReleaseMapNode(KeyMapNode &node, const QJsonObject &object, KeyMapType type, const QString &dualMode);
    bool checkForPressRelease(const QJsonObject &node);

    bool checkForMobaWheel(const QJsonObject &node);

    void setMobaWheelMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, const KeyMapType &type);

    void setMobaSkillMapNode(KeyMapNode &keyMapNode, const QJsonObject &node, KeyMapType type);

    bool checkForMobaSkill(const QJsonObject &node);

    void setBurstClickMapNode(KeyMap::KeyMapNode &keyMapNode, const QJsonObject &node, KeyMap::KeyMapType type);

    bool checkForBurstClick(const QJsonObject &node);

    void setMobaAttackMapNode(KeyMap::KeyMapNode &keyMapNode, const QJsonObject &node, KeyMap::KeyMapType type);

    bool checkForMobaAttack(const QJsonObject &node);

    void setBoost(const QJsonObject &node, KeyMapNode &keyMapNode);

private:
    static ScriptMetadata metadataFromRoot(const QJsonObject &root);

    KeyNode m_switchKey = { AT_KEY, Qt::Key_QuoteLeft };
    bool m_customMouseClick = false;
    QString m_cursorStyle;
    ScriptMetadata m_metadata;

    bool m_hasMouseMove = false;
    MouseMoveSettings m_mouseMove;
    bool m_hasSteerWheel = false;
    SteerWheelSettings m_steerWheel;
    bool m_hasMobaWheel = false;
    MobaWheelSettings m_mobaWheel;
    bool m_hasMobaAttack = false;
    MobaAttackSettings m_mobaAttack;

    // node storage; reverse maps hold indices so copies/moves stay valid
    QVector<KeyMapNode> m_nodes;

    // mapping of key/mouse event name to node index
    QMetaEnum m_metaEnumKey = QMetaEnum::fromType<Qt::Key>();
    QMetaEnum m_metaEnumMouseButtons = QMetaEnum::fromType<Qt::MouseButtons>();
    QMetaEnum m_metaEnumKeyMapType = QMetaEnum::fromType<KeyMap::KeyMapType>();
    // reverse map of key/mouse event
    QMultiHash<int, int> m_rmapKey;
    QMultiHash<int, int> m_rmapMouse;

    // non-null only while parse() collects warnings
    QStringList *m_warnSink = nullptr;
};

struct KeyMap::ParseResult
{
    bool ok = false;
    KeyMap keyMap;
    QStringList warnings;
    QString error;
};

#endif // KEYMAP_H
