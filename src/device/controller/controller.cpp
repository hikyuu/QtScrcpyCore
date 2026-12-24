#include <QApplication>
#include <QClipboard>
#include <QDebug>
#include <QThread>
#include <QTcpSocket>

#include "controller.h"
#include "controlmsg.h"
#include "devicemsg.h"
#include "inputconvertgame.h"
#include "receiver.h"
#include "videosocket.h"

ControlChannel::ControlChannel(QObject *parent) : QObject(parent) {}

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
        m_queue.enqueue(msg);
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
}

void ControlChannel::closeSocket()
{
    clearQueue();
    destroySocket();
}

void ControlChannel::dispose()
{
    closeSocket();
}

void ControlChannel::drainQueue()
{
    for (;;) {
        ControlMsg *msg = Q_NULLPTR;
        {
            QMutexLocker locker(&m_mutex);
            if (m_queue.isEmpty()) {
                m_drainScheduled = false;
                return;
            }
            msg = m_queue.dequeue();
        }
        if (!msg) {
            continue;
        }
        const QByteArray data = msg->serializeData();
        delete msg;
        if (data.isEmpty()) {
            continue;
        }
        if (m_socket && m_socket->state() == QAbstractSocket::ConnectedState) {
            m_socket->write(data);
        }
    }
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

    m_controlThread = new QThread;
    m_controlChannel = new ControlChannel;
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
        m_inputConvert->mouseEvent(from, frameSize, showSize);
    }
}

void Controller::rawMouseEvent(int dx, int dy, DWORD buttons){
    if (m_inputConvert) {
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
        m_inputConvert->wheelEvent(from, frameSize, showSize);
    }
}

void Controller::keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize)
{
    if (m_inputConvert) {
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
