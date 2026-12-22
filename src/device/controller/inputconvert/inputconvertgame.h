#ifndef INPUTCONVERTGAME_H
#define INPUTCONVERTGAME_H

#include <QApplication>
#include <QElapsedTimer>
#include <QMutex>
#include <QPainterPath>
#include <QPointF>
#include <QQueue>
#include <QScreen>
#include <QTimer>
#include <QWidget>

#include "inputconvertnormal.h"
#include "keymap.h"
#include "maskwidget.h"
#include "touchinjectoradapter.h"
#include "touchmanager.h"
#include "inputconvertgame_utils.h"

#define MULTI_TOUCH_MAX_NUM 10
const int MAX_HISTORY = 3; // 保留最近3个点

class InputConvertMoba;
class MobaWheelToggleMode;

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
#include "inputconvertgame_vars.h"

    // MOBA helper module
    InputConvertMoba *m_moba = nullptr;

    friend class InputConvertMoba;
    friend class MobaWheelToggleMode;

    void processRotaryTable(const KeyMap::KeyMapNode &node, const QKeyEvent *constpos);
    void switchMouse(const KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void processDualMode(KeyMap::KeyMapNode &node, const QKeyEvent *from);
    void processType(KeyMap::KeyMapNode node, const QKeyEvent *from);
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

    void processBurstClick(const KeyMap::KeyMapNode &node, int key, bool press);

    void processKeyBoardBurstClick(const KeyMap::KeyMapNode &node, const QKeyEvent *from);

    void cycleClick(QPointF pos, int clickInterval, int i1);

    void stopMobaWheel();

    void onResetMoveTimer();

    void onStopMobaWheelTimer();

    void dragStop();

    QTimer *ensureDragDelayTimer();
    void clearDragDelayTimer();

    // 技能交互期间暂停普攻连点并释放当前活动普攻触摸
    quint64 beginSkillInteraction(int key);
    void endSkillInteraction(int key, quint64 token);
    // 按基础键无条件清理暂停状态，避免按下/抬起映射到不同节点时 token 残留
    void clearSkillInteraction(int key);
    void releaseActiveBurstTouches();
    bool isBurstClickPaused() const;
    bool isMobaKeymap();

    KeyMap::KeyMapNode getNode(const QKeyEvent *from);

    bool checkBoundary(const QPointF &currentConvertPos) const;

    bool mouseMove(const QPointF &currentConvertPos);


    void generateArcPath(const QPointF &start, const QPointF &end);

    static void getDelayQueue(
        QQueue<QPointF> &queuePos,
        QQueue<quint32> &queueTimer,
        bool detect,
        quint32 stepTimer,
        quint32 randomTimer,
        int endFrame,
        const QPainterPath &path);

    void updatePosition(const QPointF &newPos);

    bool checkOutOfBoundary(const QPoint &pos, int oneOfSevenWidth, int oneOfSevenHeight) const;

    void activated(bool isActive) override;

    void keyboard(void *pVoid) override;

    void prepareToDelete() override;    

    static QPointF pointAtPercent(const QPointF &start, const QPointF &end, double percent);

    void mouseMove();

    void onLoopTimer();

    static QPointF calcPerspectiveSkillDistance(const QPointF &rawPos, const QPointF &centerPos, double skillRatio);
};

#endif // INPUTCONVERTGAME_H
