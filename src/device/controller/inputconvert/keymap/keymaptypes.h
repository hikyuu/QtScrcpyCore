#ifndef KEYMAPTYPES_H
#define KEYMAPTYPES_H

#include <QObject>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

#include "keycodes.h"

#define MAX_DELAY_CLICK_NODES 50

// 键位脚本的纯类型与数据结构，不含解析与查询逻辑。
// KeyMap / KeyMapParser 继承本结构，以保留 KeyMap::KMT_CLICK、KeyMap::KeyNode 等既有名字。
struct KeyMapTypes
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
                KeyNode quickCastKeyNode; // quickCastKey + quickCastModifier 组合键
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
                KeyNode keyNode;                  // 普通攻击键，JSON 缺省为鼠标左键
                QPointF attackPos = { 0.0, 0.0 }; // 普通攻击按钮坐标
                QPointF minionPos = { 0.0, 0.0 }; // 小兵按钮坐标（Shift）
                QPointF towerPos = { 0.0, 0.0 };  // 拆塔按钮坐标（Alt）
                double rate = 10;                 // 循环点击频率
                double skillRatio = 3.3;          // 鼠标方位映射灵敏度，与技能算法一致
                KeyNode directionKey;             // 鼠标方位映射键，缺省 Space（按住生效）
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

    // 脚本顶层元数据：moba 标记与应用包名（packages 支持字符串数组或单个字符串）。
    struct ScriptMetadata
    {
        bool moba = false;
        QStringList packages;
    };

    // 一份脚本解析出的全部数据（KeyMap 的值部分）。
    struct KeyMapData
    {
        KeyNode switchKey = { AT_KEY, Qt::Key_QuoteLeft };
        bool customMouseClick = false;
        QString cursorStyle;
        ScriptMetadata metadata;

        bool hasMouseMove = false;
        MouseMoveSettings mouseMove;
        bool hasSteerWheel = false;
        SteerWheelSettings steerWheel;
        bool hasMobaWheel = false;
        MobaWheelSettings mobaWheel;
        bool hasMobaAttack = false;
        MobaAttackSettings mobaAttack;

        QVector<KeyMapNode> nodes;
    };
};

#endif // KEYMAPTYPES_H
