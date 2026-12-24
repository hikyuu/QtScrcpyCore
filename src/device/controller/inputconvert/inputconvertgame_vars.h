#ifndef INPUTCONVERTGAME_VARS_H
#define INPUTCONVERTGAME_VARS_H

#include <QList>
#include <QMap>
#include <QMutex>
#include <QPainterPath>
#include <QPoint>
#include <QPointF>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QSize>
#include <QTimer>
#include <QVector>

#include "keymap.h"
#include "touchmanager.h"

// This header is expected to be included inside the `private:` section of
// `InputConvertGame` class and provides the private member declarations.

ControllerTouchSink m_touchSink;
TouchManager *m_touchManager = nullptr;

QTimer *loopTimer = nullptr;

void stopAllInteractions(bool restoreCursor);

QSize m_frameSize;
QSize m_showSize;
double m_showSizeRatio{};
bool m_gameMap = false;
// 输入侧光标状态（样式/普攻/隐藏）：与 Mouse 侧共用 CursorState 语义，不再各自维护布尔
CursorState m_cursorState;
bool m_customNormalMouseClick = false;
//准心模式鼠标移动镜头
bool m_pointerMode = false;
KeyMap m_keyMap;
QMap<int, QPointF> m_keyPosMap;
QPointF m_currentSpeedRatio;
quint64 m_interactionEpoch = 0;

// 与 MOBA 协作模块共享的交互状态（方向盘/技能拖拽/普攻连点/暂停令牌）
// 统一由 GameInputContext 持有；以下引用保留原有成员名，InputConvertGame 内部逻辑无需改动。
SteerWheelState &m_ctrlSteerWheel = m_context.steerWheel();
SkillDragState &m_dragDelayData = m_context.dragDelay();
bool &m_mobaMouseMovePending = m_context.mobaMouseMovePending();

// 普攻/连点/暂停令牌的唯一所有者；触摸经 m_touchManager 注入
std::unique_ptr<AttackGesture> m_attack;

// mouse move
struct
{
    int dx = 0;
    int dy = 0;
    QPointF startPos;
    QPointF lastConvertPos;
    QPointF processedPos;
    bool waitClick = false;
    QPointF cursorPos;
    QPoint centerPos;
    bool outOfBoundary = false;
    QPointF lastPos = { 0.0, 0.0 };
    TouchManager::TouchHandle focusTouch;
    bool touching = false;
    double leftBoundary = 0.3;
    double topBoundary = 0.1;
    double maxBoundary = 0.9;
    QTimer resetMoveTimer;
    int resetMoveDelay = 100;
    bool needResetTouch = true;
    bool smallEyes = false;
    bool rotaryTable = false;
    QMutex mouseMutex;
    int count = 0;
} m_ctrlMouseMove;

struct DragData
{
    int pressKey = 0;
    QPointF startPos;
    QPointF currentPos;
    QQueue<QPointF> queuePos;
};
struct
{
    QPointF startPos;
    QPointF currentPos;
    QPointF endPos;
    QPointF zoomPos;
    QList<DragData> dragData;
    QTimer *timer = nullptr;
    QTimer *upTimer = nullptr;
    QQueue<QPointF> queuePos;
    int stepTime = 0;
    int pressKey = 0;
    bool wheeling = false;
    int wheelDelayUpTime = 200;
} m_wheelDelayData;

#endif // INPUTCONVERTGAME_VARS_H
