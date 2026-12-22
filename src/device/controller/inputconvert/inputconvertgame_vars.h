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
#include "maskwidget.h"
#include "touchinjectoradapter.h"
#include "touchmanager.h"

// This header is expected to be included inside the `private:` section of
// `InputConvertGame` class and provides the private member declarations.

TouchManager *m_touchManager = nullptr;
TouchInjectorAdapter *m_touchInjector = nullptr;

QTimer *loopTimer = nullptr;

void stopAllInteractions(bool restoreCursor);

QSize m_frameSize;
QSize m_showSize;
double m_showSizeRatio{};
bool m_gameMap = false;
bool m_attackCursorActive = false;
QPointer<MaskWidget> m_maskWidget;
bool m_customNormalMouseClick = false;
//准心模式鼠标移动镜头
bool m_pointerMode = false;
KeyMap m_keyMap;
QMap<int, QPointF> m_keyPosMap;
QSet<int> m_burstClickKeySet;
// 连点循环代际号：同一按键重启目标时递增，旧 QTimer::singleShot 回调据此自动失效
QMap<int, quint64> m_burstClickToken;
quint64 m_burstClickSerial = 0;
QMap<int, TouchInjectorAdapter::TouchHandle> m_burstClickActiveHandles;
QMap<int, quint64> m_skillPauseTokens;
QMap<int, quint64> m_clickPauseTokens;
quint64 m_skillPauseSerial = 0;
quint64 m_interactionEpoch = 0;
QPointF m_currentSpeedRatio;
//    QPoint lastAbsolutePos;
// steer wheel
struct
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
        bool skillPressed = false;
        bool quickCast = false;
        bool mouseMapping = false;
        bool toggleMode = false;
        QPointF localPos;
        double skillOffset{};
    } mobaWheel;
} m_ctrlSteerWheel;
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
    int focusTouchID = -1;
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

// for drag delay
struct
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
} m_dragDelayData;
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

bool m_mobaMouseMovePending = false;

#endif // INPUTCONVERTGAME_VARS_H
