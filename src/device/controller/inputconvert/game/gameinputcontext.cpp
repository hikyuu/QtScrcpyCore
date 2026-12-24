#include "gameinputcontext.h"

#include <QRandomGenerator>
#include <QTimeLine>
#include <utility>

void GameInputContext::bind(const KeyMap *keyMap,
                            const QSize *showSize,
                            TouchManager *touchManager,
                            QTimer *loopTimer,
                            QObject *receiver)
{
    m_keyMap = keyMap;
    m_showSize = showSize;
    m_touchManager = touchManager;
    m_loopTimer = loopTimer;
    m_receiver = receiver;
}

void GameInputContext::setProcessCustomMouseClickHandler(std::function<bool(const QMouseEvent *)> handler)
{
    m_processCustomMouseClick = std::move(handler);
}

void GameInputContext::setProcessMouseClickHandler(std::function<void(const QMouseEvent *, const KeyMap::KeyMapNode &)> handler)
{
    m_processMouseClick = std::move(handler);
}

void GameInputContext::setDragTimeoutHandler(std::function<void()> handler)
{
    m_dragTimeout = std::move(handler);
}

void GameInputContext::ensureLoopTimerRunning()
{
    if (m_loopTimer && !m_loopTimer->isActive()) {
        m_loopTimer->start();
    }
}

QTimer *GameInputContext::createDragDelayTimer()
{
    auto *timer = new QTimer(m_receiver);
    timer->setSingleShot(true);
    QObject::connect(timer, &QTimer::timeout, m_receiver, [this]() {
        if (m_dragTimeout) {
            m_dragTimeout();
        }
    });
    return timer;
}

bool GameInputContext::processCustomMouseClick(const QMouseEvent *from)
{
    if (m_processCustomMouseClick) {
        return m_processCustomMouseClick(from);
    }
    return false;
}

void GameInputContext::processMouseClick(const QMouseEvent *from, const KeyMap::KeyMapNode &node)
{
    if (m_processMouseClick) {
        m_processMouseClick(from, node);
    }
}

void GameInputContext::getDelayQueue(
    QQueue<QPointF> &queuePos,
    QQueue<quint32> &queueTimer,
    const bool detect,
    quint32 stepTimer,
    const quint32 randomTimer,
    int endFrame,
    const QPainterPath &path)
{
    QTimeLine timeline;

    if (detect) {
        timeline.setEasingCurve(QEasingCurve::OutCirc);
        endFrame = 60;
    }
    if (stepTimer < 1) {
        stepTimer = 1;
    }
    timeline.setFrameRange(0, endFrame);
    QQueue<QPointF> queue;
    QQueue<quint32> queue2;

    for (int i = 1; i <= timeline.endFrame(); ++i) {
        const qreal progress = timeline.easingCurve().valueForProgress(i / static_cast<qreal>(timeline.endFrame()));
        QPointF pos = path.pointAtPercent(progress);
        queue.enqueue(pos);

        if (randomTimer > 0) {
            const quint32 randomDelay = QRandomGenerator::global()->bounded(randomTimer);
            // convert frame-based timers to milliseconds
            queue2.enqueue((stepTimer + randomDelay));
        } else {
            // 否则直接使用stepTimer（转换为毫秒）
            queue2.enqueue(stepTimer);
        }
    }

    queuePos = queue;
    queueTimer = queue2;
}
