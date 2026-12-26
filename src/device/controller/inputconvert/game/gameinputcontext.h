#ifndef GAMEINPUTCONTEXT_H
#define GAMEINPUTCONTEXT_H

#include <functional>
#include <utility>

#include <QObject>
#include <QPainterPath>
#include <QPointF>
#include <QQueue>
#include <QSize>
#include <QTimer>
#include <QVector>

#include "keymap.h"
#include "touchmanager.h"

class QMouseEvent;
class GameLoop;

// 方向盘 + MOBA 轮盘共享状态（原 InputConvertGame::m_ctrlSteerWheel）
struct SteerWheelState
{
    // the first key wheelPressed
    int touchKey = Qt::Key_sterling;
    bool pressedUp = false;
    bool pressedDown = false;
    bool pressedLeft = false;
    bool pressedRight = false;
    bool pressedBoost = false;
    bool clickMode = false;
    bool wheeling = false;
    bool simulateWheel = true;
    double scaleRatio = 0.6;
    bool fixedStick = false;
    bool keepMove = false;
    QPointF clickPos;
    QPointF centerPos;
    qint64 lastDirectionKeyTime = 0;
    // for delay
    struct
    {
        QPointF currentPos;
        QPainterPath path;
        QVector<QPointF> historyPoints;
        QQueue<QPointF> queuePos;
        QQueue<quint32> queueTimer; // stores per-point delay in milliseconds
        quint32 msAccum = 0;        // accumulated milliseconds since last dequeue
        int pressedNum = 0;
        QPointF endPos;
        QPointF shakeEndPos;
        QPointF offsetY;
        QPointF middlePoint;
        bool isEnd = true;
    } delayData;
    struct
    {
        double speedRatio{};
        double skillRatio{};
        QPointF characterCenterPos;
        QPointF wheelCenterPos;
        QPointF endPos;
        bool mouseWheeling = false;
        bool buttonPressed = false;
        bool quickCast = false;
        bool mouseMapping = false;
        bool toggleMode = false;
        QPointF localPos;
        double skillOffset{};
    } mobaWheel;
};

// 技能/拖拽延迟队列共享状态（原 InputConvertGame::m_dragDelayData）
struct SkillDragState
{
    QPointF startPos;
    QPointF currentPos;
    QTimer *timer = nullptr;
    QTimer *upTimer = nullptr;
    QPainterPath path;
    QQueue<QPointF> queuePos;
    QQueue<quint32> queueTimer;
    int pressKey = 0;
    bool allowUp = true;
    int dragDelayUpTime = 0;
};

// InputConvertGame 与 MOBA 协作模块（InputConvertMoba / MobaWheelToggleMode）之间唯一的
// 内部接缝：持有双方共享的交互状态（方向盘/技能拖拽/mouse move pending）与共享资源
// （KeyMap/showSize/TouchManager/loopTimer），并只向协作模块暴露它们需要的操作。
// 连点/暂停令牌与 MOBA 普攻状态已收进 AttackGesture，不再在此重复持有。
// 由 InputConvertGame 按值持有并在构造时显式传入，取代原先通过 friend 直接访问私有成员的方式。
class GameInputContext
{
public:
    GameInputContext() = default;
    GameInputContext(const GameInputContext &) = delete;
    GameInputContext &operator=(const GameInputContext &) = delete;

    // 由 InputConvertGame 构造时绑定外部资源与委托回调
    void bind(const KeyMap *keyMap, const QSize *showSize, TouchManager *touchManager, GameLoop *loop, QObject *receiver);
    void setProcessCustomMouseClickHandler(std::function<bool(const QMouseEvent *)> handler);
    void setProcessMouseClickHandler(std::function<void(const QMouseEvent *, const KeyMap::KeyMapNode &)> handler);
    void setDragTimeoutHandler(std::function<void()> handler);

    // 共享状态访问
    SteerWheelState &steerWheel() { return m_steerWheel; }
    const SteerWheelState &steerWheel() const { return m_steerWheel; }
    SkillDragState &dragDelay() { return m_dragDelay; }
    const SkillDragState &dragDelay() const { return m_dragDelay; }
    const KeyMap &keyMap() const { return *m_keyMap; }
    const QSize &showSize() const { return *m_showSize; }
    TouchManager *touchManager() const { return m_touchManager; }

    bool mobaMouseMovePending() const { return m_mobaMouseMovePending; }
    bool &mobaMouseMovePending() { return m_mobaMouseMovePending; }
    void setMobaMouseMovePending(bool pending) { m_mobaMouseMovePending = pending; }

    void ensureLoopTimerRunning();
    QTimer *createDragDelayTimer();

    // 委托回 InputConvertGame 的共享鼠标点击处理
    bool processCustomMouseClick(const QMouseEvent *from);
    void processMouseClick(const QMouseEvent *from, const KeyMap::KeyMapNode &node);

    static QPointF calcPerspectiveSkillDistance(const QPointF &rawPos, const QPointF &centerPos, double skillRatio);

    static void getDelayQueue(QQueue<QPointF> &queuePos,
                              QQueue<quint32> &queueTimer,
                              bool detect,
                              quint32 stepTimer,
                              quint32 randomTimer,
                              int endFrame,
                              const QPainterPath &path);

private:
    SteerWheelState m_steerWheel;
    SkillDragState m_dragDelay;

    const KeyMap *m_keyMap = nullptr;
    const QSize *m_showSize = nullptr;
    TouchManager *m_touchManager = nullptr;
    GameLoop *m_loop = nullptr;
    QObject *m_receiver = nullptr;

    std::function<bool(const QMouseEvent *)> m_processCustomMouseClick;
    std::function<void(const QMouseEvent *, const KeyMap::KeyMapNode &)> m_processMouseClick;
    std::function<void()> m_dragTimeout;

    bool m_mobaMouseMovePending = false;
};

#endif // GAMEINPUTCONTEXT_H
