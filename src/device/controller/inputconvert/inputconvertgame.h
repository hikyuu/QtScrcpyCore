#ifndef INPUTCONVERTGAME_H
#define INPUTCONVERTGAME_H

#include <QApplication>
#include <QElapsedTimer>
#include <QMutex>
#include <QPainterPath>
#include <QPointF>
#include <QPointer>
#include <QQueue>
#include <QScreen>
#include <QTimer>
#include <QWidget>

#include <memory>

#include "inputconvertnormal.h"
#include "keymap.h"
#include "touchmanager.h"
#include "inputconvertgame_utils.h"
#include "game/gameinputcontext.h"
#include "../../mouse/cursorstate.h"

#define MULTI_TOUCH_MAX_NUM 10
const int MAX_HISTORY = 3; // 保留最近3个点

class Controller;
class InputConvertMoba;
class AttackGesture;

// 生产环境的 TouchSink：把 TouchManager 的语义事件编码为 ControlMsg 并投递到 Controller。
class ControllerTouchSink : public TouchSink
{
public:
    explicit ControllerTouchSink(Controller *controller);
    ~ControllerTouchSink() override;

    void injectTouch(quint64 id,
                     AndroidMotioneventAction action,
                     const QRect &position,
                     float pressure) override;

private:
    QPointer<Controller> m_controller;
};

class InputConvertGame : public InputConvertNormal
{
    Q_OBJECT
public:
    InputConvertGame(Controller *controller);

    virtual ~InputConvertGame();

    virtual void mouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize);

    virtual void wheelEvent(const QWheelEvent *from, const QSize &frameSize, const QSize &showSize);

    virtual void rawMouseEvent(int dx, int dy, DWORD buttons);

    virtual void keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize);

    virtual bool isCurrentCustomKeymap();

    const KeyMap *keyMap() const override;

    // 与 rawMouseEvent 的生效条件保持一致：仅在自定义键位、非准心模式且有鼠标移动映射时
    // 才需要系统级原始鼠标输入
    bool needsRawMouseInput() override;

    void loadKeyMap(const QString &json);

    virtual void setMouseMoveRefSize(const QSize &size);

    void setGameMapEnabled(bool enabled) override;

    // 普通攻击状态变化时由 InputConvertMoba 通知，用于切换手机端指针样式
    void setAttackCursorActive(bool active);

protected:
    void updateSize(const QSize &frameSize, const QSize &showSize);

    // 鼠标移动基准 = 设备物理分辨率(长边×短边)。
    // 连接设备时由 Device 注入；未取到时回退默认值(= keymap 调参基准)。
    QSize m_mouseMoveRefSize = QSize(3096, 2064);

    void sendKeyEvent(AndroidKeyeventAction action, AndroidKeycode keyCode);

    // steer wheel
    void processSteerWheel(const KeyMap::KeyMapNode &node, const QKeyEvent *from);

    // click
    void processKeyClick(bool clickTwice, const KeyMap::KeyMapNode &node, const QKeyEvent *from);

    // click mutil
    void processKeyClickMulti(const KeyMap::DelayClickNode *nodes, const int count, const double pressTime, const QKeyEvent *from);

    // drag
    void processKeyDrag(const QPointF &startPos, QPointF endPos, const QKeyEvent *from);

    // android key
    void processAndroidKey(AndroidKeycode androidKey, QEvent::Type type);

    // mouse
    bool processMouseClick(const QMouseEvent *from);

    void processMouseClick(const QMouseEvent *from, const KeyMap::KeyMapNode &node);

    bool processCustomMouseClick(const QMouseEvent *from);

    bool processMouseMove(const QMouseEvent *from);

    static void moveCursorTo(const QMouseEvent *from, const QPoint &localPosPixel);

    bool mouseMoveStartTouch(const QPointF pos);

    void mouseMoveStopTouch(bool delay);

    void startMouseMoveTimer();

    void stopMouseMoveTimer();

    bool switchGameMap();

    bool checkCursorPos(const QMouseEvent *from);

    void hideMouseCursor(bool hide);

    void getCurvedDelayQueue(const QPointF &start, const QPointF &end, int stepCount, QQueue<QPointF> &queuePos, QQueue<quint32> &queueTimer);

signals:

    void mouseCursorHided(bool hide);
    void mouseCursorStyleChanged(bool lolCursor);
    void mouseCursorAttackChanged(bool active);

private slots:

    void onSteerWheelTimer();

    void onDragTimer();

    void onWheelScrollTimer();

    void onWheelUpTimer();

private:
    // 与 MOBA 协作模块共享的交互状态与操作，取代原先的 friend 访问
    GameInputContext m_context;
#include "inputconvertgame_vars.h"

    // MOBA helper module
    InputConvertMoba *m_moba = nullptr;

    void processRotaryTable(const KeyMap::KeyMapNode &node, const QKeyEvent *constpos);
    void switchMouse(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void processDualMode(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void processType(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void setMousePos(bool b, const KeyMap::KeyMapNode &node);

    void processPressRelease(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void switchMouse(const KeyMap::KeyMapNode &node, bool forceSwitchOn, bool forceSwitchOff);

    bool processMobaWheel(const QMouseEvent *from);

    bool processMobaMouseMove(const QMouseEvent *from);

    void processMobaMouseMoveInternal();

    bool processMobaMouseClick(const QMouseEvent *from);

    void processMobaWheelKey(const QKeyEvent *from);

    static double calcDistance(const QPointF &point1, const QPointF &point2);

    void onWheelTimer(int key);

    void processMobaSkill(const KeyMap::KeyMapNode &node, const QKeyEvent *pEvent);

    void processKeyBoardBurstClick(const KeyMap::KeyMapNode &node, const QKeyEvent *from);

    void onResetMoveTimer();

    void onStopMobaWheelTimer();

    void dragStop();

    QTimer *ensureDragDelayTimer();
    void clearDragDelayTimer();

    bool isMobaKeymap();

    const KeyMap::KeyMapNode &getNode(const QKeyEvent *from);

    bool checkBoundary(const QPointF &currentConvertPos) const;

    bool mouseMove(const QPointF &currentConvertPos);


    void generateArcPath(const QPointF &start, const QPointF &end);

    void updatePosition(const QPointF &newPos);

    bool checkOutOfBoundary(const QPoint &pos, int oneOfSevenWidth, int oneOfSevenHeight) const;

    void activated(bool isActive) override;

    void prepareToDelete() override;    

    static QPointF pointAtPercent(const QPointF &start, const QPointF &end, double percent);

    void mouseMove();

    void onLoopTimer();

    // 8ms 循环按需启停：仅在有等待处理的交互状态时运行
    void ensureLoopTimerRunning();
    void stopLoopTimerIfIdle();
    bool hasPendingLoopWork() const;
};

#endif // INPUTCONVERTGAME_H
