#include <QApplication>
#include <QClipboard>
#include <QDebug>
#include <QJsonObject>
#include <QThread>
#include <QTcpSocket>
#include <QTimer>
#include <QVector>

#include "controller.h"
#include "controlmsg.h"
#include "devicemsg.h"
#include "inputconvertgame.h"
#include "receiver.h"
#include "videosocket.h"

namespace
{

const int kStatsLogIntervalMs = 5 * 60 * 1000;

// 在一次输入处理期间激活埋点上下文，保证异常/提前返回也能恢复
class InputTraceScope
{
public:
    InputTraceScope(bool &active, qint64 &startNs)
        : m_active(active), m_startNs(startNs), m_prevActive(active), m_prevStart(startNs)
    {
        m_active = true;
        m_startNs = qsc::monotonicNanos();
    }

    ~InputTraceScope()
    {
        m_active = m_prevActive;
        m_startNs = m_prevStart;
    }

private:
    bool &m_active;
    qint64 &m_startNs;
    bool m_prevActive;
    qint64 m_prevStart;
};

} // namespace

ControlChannel::ControlChannel(std::shared_ptr<qsc::InputLatencyMetrics> metrics, QObject *parent)
    : QObject(parent), m_latency(metrics)
{
    m_statsTimer = new QTimer(this);
    m_statsTimer->setInterval(kStatsLogIntervalMs);
    connect(m_statsTimer, &QTimer::timeout, this, &ControlChannel::logStats);
}

ControlChannel::~ControlChannel()
{
    destroySocket();
    clearQueue();
}

void ControlChannel::post(ControlMsg *msg)
{
    if (!msg) {
        return;
    }
    bool needSchedule = false;
    {
        QMutexLocker locker(&m_mutex);
        ++m_stats.posted;
        // 同一指针连续入队的触摸 MOVE 只保留最新位置：旧的尚未写出，丢弃不会改变最终状态，
        // 可避免高回报率鼠标/长按拖动在通道积压时形成滞后的移动队列。
        if (msg->isTouchMove()) {
            ++m_stats.touchMoves;
        }
        if (!m_queue.isEmpty() && m_queue.last() && m_queue.last()->canCoalesceTouchMove(*msg)) {
            delete m_queue.last();
            m_queue.last() = msg;
            ++m_stats.mergedMoves;
        } else {
            m_queue.enqueue(msg);
        }
        if (!m_drainScheduled) {
            m_drainScheduled = true;
            needSchedule = true;
        }
    }
    if (needSchedule) {
        QMetaObject::invokeMethod(this, [this]() { drainQueue(); }, Qt::QueuedConnection);
    }
}

void ControlChannel::adoptSocket(QTcpSocket *socket)
{
    if (!socket) {
        return;
    }
    destroySocket();
    m_socket = socket;
    connect(m_socket, &QTcpSocket::readyRead, this, &ControlChannel::onReadyRead);
    if (m_socket->bytesAvailable() > 0) {
        onReadyRead();
    }
    if (m_statsTimer && !m_statsTimer->isActive()) {
        m_statsTimer->start();
    }
}

void ControlChannel::closeSocket()
{
    if (m_statsTimer) {
        m_statsTimer->stop();
    }
    clearQueue();
    destroySocket();
}

void ControlChannel::dispose()
{
    closeSocket();
}

void ControlChannel::drainQueue()
{
    struct BatchItem
    {
        ControlMsg *msg;
        qint64 dequeueNs;
    };
    struct TraceSample
    {
        qint64 startNs;
        qint64 enqueueNs;
        qint64 dequeueNs;
    };
    // 一次最多合并 64 条消息写出，避免极端积压时单次序列化/写入过大而拉高后续输入延迟
    constexpr int kMaxBatchMessages = 64;

    for (;;) {
        QVector<BatchItem> batch;
        {
            QMutexLocker locker(&m_mutex);
            if (m_queue.isEmpty()) {
                m_drainScheduled = false;
                return;
            }
            const int count = qMin(m_queue.size(), kMaxBatchMessages);
            batch.reserve(count);
            for (int i = 0; i < count; ++i) {
                ControlMsg *msg = m_queue.dequeue();
                batch.append({ msg, qsc::monotonicNanos() });
            }
        }

        QByteArray payload;
        QVector<TraceSample> traces;
        traces.reserve(batch.size());
        quint64 sentMessages = 0;
        for (const BatchItem &item : batch) {
            ControlMsg *msg = item.msg;
            if (!msg) {
                continue;
            }
            const qint64 traceStartNs = msg->latencyStartNs();
            const qint64 traceEnqueueNs = msg->latencyEnqueueNs();
            const QByteArray data = msg->serializeData();
            delete msg;
            if (data.isEmpty()) {
                continue;
            }
            payload.append(data);
            ++sentMessages;
            if (traceStartNs >= 0 && traceEnqueueNs >= 0) {
                traces.append({ traceStartNs, traceEnqueueNs, item.dequeueNs });
            }
        }
        if (payload.isEmpty()) {
            continue;
        }
        if (m_socket && m_socket->state() == QAbstractSocket::ConnectedState) {
            // 队列中已有消息合并成单次 write + flush，不增加等待，仅减少系统调用与小包数量
            m_socket->write(payload);
            m_socket->flush();
            const qint64 writeNs = qsc::monotonicNanos();
            {
                QMutexLocker locker(&m_mutex);
                ++m_stats.writeBatches;
                m_stats.writtenMsgs += sentMessages;
                m_stats.bytesWritten += static_cast<quint64>(payload.size());
            }
            if (m_latency) {
                for (const TraceSample &trace : traces) {
                    m_latency->recordLocal(trace.startNs, trace.enqueueNs, trace.dequeueNs, writeNs);
                }
            }
        }
    }
}

void ControlChannel::logStats()
{
    Stats snapshot;
    {
        QMutexLocker locker(&m_mutex);
        snapshot = m_stats;
        m_stats = Stats();
    }
    qInfo().nospace() << "ControlChannel stats (5min): posted=" << snapshot.posted
                      << " touchMoves=" << snapshot.touchMoves
                      << " mergedMoves=" << snapshot.mergedMoves
                      << " writeBatches=" << snapshot.writeBatches
                      << " writtenMsgs=" << snapshot.writtenMsgs
                      << " bytesWritten=" << snapshot.bytesWritten;
}

void ControlChannel::onReadyRead()
{
    if (!m_socket) {
        return;
    }
    const QByteArray data = m_socket->readAll();
    if (!data.isEmpty()) {
        emit bytesReceived(data);
    }
}

void ControlChannel::destroySocket()
{
    if (!m_socket) {
        return;
    }
    QTcpSocket *socket = m_socket;
    m_socket = Q_NULLPTR;
    QObject::disconnect(socket, nullptr, this, nullptr);
    socket->close();
    delete socket;
}

void ControlChannel::clearQueue()
{
    QMutexLocker locker(&m_mutex);
    while (!m_queue.isEmpty()) {
        delete m_queue.dequeue();
    }
    m_drainScheduled = false;
}

Controller::Controller(QString gameScript, QObject *parent)
    : QObject(parent)
{
    m_receiver = new Receiver(this);
    Q_ASSERT(m_receiver);

    m_latency = std::make_shared<qsc::InputLatencyMetrics>();
    m_controlThread = new QThread;
    m_controlChannel = new ControlChannel(m_latency);
    m_controlChannel->moveToThread(m_controlThread);
    connect(m_controlChannel, &ControlChannel::bytesReceived, this, &Controller::onControlBytesReceived, Qt::QueuedConnection);
    m_controlThread->start();

    updateScript(gameScript);
}

Controller::~Controller()
{
    if (m_inputConvert) {
        // 转换器即将随 Controller 销毁：先通知观察者丢弃其 keymap 指针，避免悬空
        emit keyMapChanged();
    }
    if (!m_controlThread) {
        return;
    }
    if (m_controlThread->isRunning()) {
        if (m_controlChannel) {
            QMetaObject::invokeMethod(m_controlChannel, [channel = m_controlChannel]() { channel->dispose(); }, Qt::BlockingQueuedConnection);
        }
        m_controlThread->quit();
        m_controlThread->wait();
    }
    delete m_controlChannel;
    m_controlChannel = Q_NULLPTR;
    delete m_controlThread;
    m_controlThread = Q_NULLPTR;
}

void Controller::postControlMsg(ControlMsg *controlMsg)
{
    if (!controlMsg) {
        return;
    }
    // 只有从键鼠输入入口同步产生的控制消息才打上输入埋点；其它后台控制消息不计入
    if (m_inputTraceActive && controlMsg->latencyStartNs() < 0) {
        controlMsg->setLatencyTimes(m_inputTraceStartNs, qsc::monotonicNanos());
    }
    if (m_controlChannel) {
        m_controlChannel->post(controlMsg);
    } else {
        delete controlMsg;
    }
}

void Controller::recvDeviceMsg(DeviceMsg *deviceMsg)
{
    if (!m_receiver) {
        return;
    }

    m_receiver->recvDeviceMsg(deviceMsg);
}

void Controller::attachControlSocket(QTcpSocket *socket)
{
    if (!socket || !m_controlThread || !m_controlChannel) {
        return;
    }
    if (socket->thread() != m_controlThread) {
        socket->setParent(Q_NULLPTR);
        socket->moveToThread(m_controlThread);
        if (socket->thread() != m_controlThread) {
            qWarning() << "move control socket to control thread failed";
            socket->deleteLater();
            return;
        }
    }
    QMetaObject::invokeMethod(m_controlChannel, [channel = m_controlChannel, socket]() { channel->adoptSocket(socket); }, Qt::QueuedConnection);
}

void Controller::closeControlSocket()
{
    if (!m_controlThread || !m_controlChannel || !m_controlThread->isRunning()) {
        return;
    }
    QMetaObject::invokeMethod(m_controlChannel, [channel = m_controlChannel]() { channel->closeSocket(); }, Qt::QueuedConnection);
}

void Controller::onControlBytesReceived(const QByteArray &data)
{
    if (data.isEmpty()) {
        return;
    }
    m_controlReadBuffer.append(data);
    if (m_controlReadBuffer.size() > DEVICE_MSG_MAX_SIZE * 2) {
        m_controlReadBuffer.clear();
        return;
    }
    for (;;) {
        DeviceMsg deviceMsg;
        qint32 consume = deviceMsg.deserialize(m_controlReadBuffer);
        if (consume <= 0) {
            if (consume < 0) {
                // 无法识别的消息类型会破坏流边界，清空缓冲避免后续消息永久卡住
                m_controlReadBuffer.clear();
            }
            break;
        }
        m_controlReadBuffer.remove(0, consume);
        if (m_receiver) {
            m_receiver->recvDeviceMsg(&deviceMsg);
        }
    }
}

void Controller::test(QRect rc)
{
    auto *controlMsg = new ControlMsg(ControlMsg::CMT_INJECT_TOUCH);
    controlMsg->setInjectTouchMsgData(
        static_cast<quint64>(POINTER_ID_MOUSE), AMOTION_EVENT_ACTION_DOWN, AMOTION_EVENT_BUTTON_PRIMARY, AMOTION_EVENT_BUTTON_PRIMARY, rc, 1.0f);
    postControlMsg(controlMsg);
}

QJsonObject Controller::hostLatencyReport() const
{
    QJsonObject host;
    if (!m_latency) {
        return host;
    }
    host.insert("traced", static_cast<double>(m_latency->localCount()));
    const qsc::LatencyStats totalStats = m_latency->localTotalStats();
    host.insert("samples", totalStats.count);

    QJsonObject stages;
    stages.insert("guiToEnqueue", qsc::latencyStatsToJson(m_latency->inputToEnqueueStats()));
    stages.insert("queueWait", qsc::latencyStatsToJson(m_latency->queueWaitStats()));
    stages.insert("serializeWrite", qsc::latencyStatsToJson(m_latency->serializeWriteStats()));
    stages.insert("total", qsc::latencyStatsToJson(totalStats));
    host.insert("stages", stages);
    return host;
}

void Controller::updateScript(const QString &gameScript)
{
    if (m_inputConvert) {
        m_inputConvert->prepareToDelete();
        delete m_inputConvert;
    }
    if (!gameScript.isEmpty()) {
        auto *convertGame = new InputConvertGame(this);
        convertGame->loadKeyMap(gameScript);
        m_inputConvert = convertGame;
        connect(convertGame, &InputConvertGame::mouseCursorHided, this, [this](bool hide) {
            emit mouseCursorHided(hide);
        });
        connect(convertGame, &InputConvertGame::mouseCursorStyleChanged, this, &Controller::mouseCursorStyleChanged);
        connect(convertGame, &InputConvertGame::mouseCursorAttackChanged, this, &Controller::mouseCursorAttackChanged);
        connect(convertGame, &InputConvertGame::mouseCursorCtrlChanged, this, &Controller::mouseCursorCtrlChanged);
    } else {
        m_inputConvert = new InputConvertNormal(this);
    }
    Q_ASSERT(m_inputConvert);
    connect(m_inputConvert, &InputConvertBase::grabCursor, this, &Controller::grabCursor);

    // 切换 keymap 会重建 InputConvert，需要把已探测到的设备尺寸重新注入
    if (m_deviceSize.isValid()) {
        m_inputConvert->setMouseMoveRefSize(m_deviceSize);
    }
    // make sure UI 侧持有的旧 keymap 指针（mask overlay）被丢弃并刷新
    emit keyMapChanged();
}

void Controller::setGameMapEnabled(bool enabled)
{
    if (m_inputConvert) {
        m_inputConvert->setGameMapEnabled(enabled);
    }
}

void Controller::setDeviceSize(const QSize &size)
{
    if (size.width() <= 0 || size.height() <= 0) {
        return;
    }
    m_deviceSize = QSize(qMax(size.width(), size.height()),
                         qMin(size.width(), size.height()));
    if (m_inputConvert) {
        m_inputConvert->setMouseMoveRefSize(m_deviceSize);
    }
}

bool Controller::isCurrentCustomKeymap() const {
    if (!m_inputConvert) {
        return false;
    }

    return m_inputConvert->isCurrentCustomKeymap();
}

bool Controller::needsRawMouseInput() const
{
    if (!m_inputConvert) {
        return false;
    }
    return m_inputConvert->needsRawMouseInput();
}

const KeyMap *Controller::keyMap() const
{
    if (!m_inputConvert) {
        return nullptr;
    }
    return m_inputConvert->keyMap();
}

void Controller::postBackOrScreenOn(bool down)
{
    ControlMsg *controlMsg = new ControlMsg(ControlMsg::CMT_BACK_OR_SCREEN_ON);
    controlMsg->setBackOrScreenOnData(down);
    if (!controlMsg) {
        return;
    }
    postControlMsg(controlMsg);
}

void Controller::postGoHome()
{
    postKeyCodeClick(AKEYCODE_HOME);
}

void Controller::postGoMenu()
{
    postKeyCodeClick(AKEYCODE_MENU);
}

void Controller::postGoBack()
{
    postKeyCodeClick(AKEYCODE_BACK);
}

void Controller::postAppSwitch()
{
    postKeyCodeClick(AKEYCODE_APP_SWITCH);
}

void Controller::postPower()
{
    postKeyCodeClick(AKEYCODE_POWER);
}

void Controller::postVolumeUp()
{
    postKeyCodeClick(AKEYCODE_VOLUME_UP);
}

void Controller::postVolumeDown()
{
    postKeyCodeClick(AKEYCODE_VOLUME_DOWN);
}

void Controller::copy()
{
    postKeyCodeClick(AKEYCODE_COPY);
}

void Controller::cut()
{
    postKeyCodeClick(AKEYCODE_CUT);
}

void Controller::expandNotificationPanel()
{
    ControlMsg *controlMsg = new ControlMsg(ControlMsg::CMT_EXPAND_NOTIFICATION_PANEL);
    if (!controlMsg) {
        return;
    }
    postControlMsg(controlMsg);
}

void Controller::collapsePanel()
{
    ControlMsg *controlMsg = new ControlMsg(ControlMsg::CMT_COLLAPSE_PANELS);
    if (!controlMsg) {
        return;
    }
    postControlMsg(controlMsg);
}

void Controller::requestDeviceClipboard()
{
    ControlMsg *controlMsg = new ControlMsg(ControlMsg::CMT_GET_CLIPBOARD);
    if (!controlMsg) {
        return;
    }
    postControlMsg(controlMsg);
}

void Controller::getDeviceClipboard(bool cut)
{
    ControlMsg *controlMsg = new ControlMsg(ControlMsg::CMT_GET_CLIPBOARD);
    if (!controlMsg) {
        return;
    }
    ControlMsg::GetClipboardCopyKey copyKey = cut ? ControlMsg::GCCK_CUT : ControlMsg::GCCK_COPY;
    controlMsg->setGetClipboardMsgData(copyKey);
    postControlMsg(controlMsg);
}

void Controller::setDeviceClipboard(bool pause)
{
    QClipboard *board = QApplication::clipboard();
    QString text = board->text();
    ControlMsg *controlMsg = new ControlMsg(ControlMsg::CMT_SET_CLIPBOARD);
    if (!controlMsg) {
        return;
    }
    controlMsg->setSetClipboardMsgData(text, pause);
    postControlMsg(controlMsg);
}

void Controller::clipboardPaste()
{
    QClipboard *board = QApplication::clipboard();
    QString text = board->text();
    postTextInput(text);
}

void Controller::postTextInput(QString &text)
{
    ControlMsg *controlMsg = new ControlMsg(ControlMsg::CMT_INJECT_TEXT);
    if (!controlMsg) {
        return;
    }
    controlMsg->setInjectTextMsgData(text);
    postControlMsg(controlMsg);
}

void Controller::setScreenPowerMode(ControlMsg::ScreenPowerMode mode)
{
    ControlMsg *controlMsg = new ControlMsg(ControlMsg::CMT_SET_SCREEN_POWER_MODE);
    if (!controlMsg) {
        return;
    }
    controlMsg->setSetScreenPowerModeData(mode);
    postControlMsg(controlMsg);
}

void Controller::mouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize)
{
    if (m_inputConvert) {
        InputTraceScope trace(m_inputTraceActive, m_inputTraceStartNs);
        m_inputConvert->mouseEvent(from, frameSize, showSize);
    }
}

void Controller::rawMouseEvent(int dx, int dy, DWORD buttons){
    if (m_inputConvert) {
        InputTraceScope trace(m_inputTraceActive, m_inputTraceStartNs);
        m_inputConvert->rawMouseEvent(dx, dy, buttons);
    }
};
void Controller::activated(bool isActive){
    if (m_inputConvert) {
        m_inputConvert->activated(isActive);
    }
};

void Controller::wheelEvent(const QWheelEvent *from, const QSize &frameSize, const QSize &showSize)
{
    if (m_inputConvert) {
        InputTraceScope trace(m_inputTraceActive, m_inputTraceStartNs);
        m_inputConvert->wheelEvent(from, frameSize, showSize);
    }
}

void Controller::keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize)
{
    if (m_inputConvert) {
        InputTraceScope trace(m_inputTraceActive, m_inputTraceStartNs);
        m_inputConvert->keyEvent(from, frameSize, showSize);
    }
}

void Controller::postKeyCodeClick(AndroidKeycode keycode)
{
    ControlMsg *controlEventDown = new ControlMsg(ControlMsg::CMT_INJECT_KEYCODE);
    if (!controlEventDown) {
        return;
    }
    controlEventDown->setInjectKeycodeMsgData(AKEY_EVENT_ACTION_DOWN, keycode, 0, AMETA_NONE);
    postControlMsg(controlEventDown);

    ControlMsg *controlEventUp = new ControlMsg(ControlMsg::CMT_INJECT_KEYCODE);
    if (!controlEventUp) {
        return;
    }
    controlEventUp->setInjectKeycodeMsgData(AKEY_EVENT_ACTION_UP, keycode, 0, AMETA_NONE);
    postControlMsg(controlEventUp);
}
