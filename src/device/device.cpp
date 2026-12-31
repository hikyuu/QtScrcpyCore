#include <QDir>
#include <QMessageBox>
#include <QTimer>

#include "controller.h"
#include "devicemsg.h"
#include "decoder.h"
#include "device.h"
#include "filehandler.h"
#include "recorder.h"
#include "server.h"
#include "demuxer.h"
#include "mouse/mouse.h"

extern "C"
{
#include "libavutil/frame.h"
}

namespace qsc {

Device::Device(DeviceParams params, QObject *parent) : IDevice(parent), m_params(params)
{
    if (!params.display && !m_params.recordFile) {
        qCritical("not display must be recorded");
        return;
    }

    if (params.display) {
        m_decoder = new Decoder([this](AVFrame *retainedFrame) {
            if (!retainedFrame) {
                return;
            }
            // retainedFrame 的引用计数由 frame.owner 接管，观察者可以拷贝到其他线程继续读取，
            // 最后一个 owner 释放时自动 av_frame_free
            VideoFrame frame;
            frame.width = retainedFrame->width;
            frame.height = retainedFrame->height;
            frame.dataY = retainedFrame->data[0];
            frame.dataU = retainedFrame->data[1];
            frame.dataV = retainedFrame->data[2];
            frame.linesizeY = retainedFrame->linesize[0];
            frame.linesizeU = retainedFrame->linesize[1];
            frame.linesizeV = retainedFrame->linesize[2];
            frame.owner = std::shared_ptr<void>(retainedFrame, [](void *ptr) {
                AVFrame *f = static_cast<AVFrame *>(ptr);
                av_frame_free(&f);
            });
            for (const auto& item : m_deviceObservers) {
                item->onFrame(frame);
            }
        }, this);
        m_fileHandler = new FileHandler(this);
        m_controller = new Controller(params.gameScript, this);
    }

    m_stream = new Demuxer(this);

    m_server = new Server(this);

    m_mouse = new Mouse(this, m_params);

    if (m_params.recordFile && !m_params.recordPath.trimmed().isEmpty()) {
        QString absFilePath;
        QString fileDir(m_params.recordPath);
        if (!fileDir.isEmpty()) {
            QDateTime dateTime = QDateTime::currentDateTime();
            QString fileName = dateTime.toString("_yyyyMMdd_hhmmss_zzz");
            fileName = m_params.serial + fileName + "." + m_params.recordFileFormat;
            QDir dir(fileDir);
            absFilePath = dir.absoluteFilePath(fileName);
        }
        m_recorder = new Recorder(absFilePath, this);
    }
    initSignals();
}

Device::~Device()
{
    Device::disconnectDevice();
}

void Device::setUserData(void *data)
{
    m_userData = data;
}

void *Device::getUserData()
{
    return m_userData;
}

void Device::registerDeviceObserver(DeviceObserver *observer)
{
    m_deviceObservers.insert(observer);
}

void Device::deRegisterDeviceObserver(DeviceObserver *observer)
{
    m_deviceObservers.erase(observer);
}

const QString &Device::getSerial()
{
    return m_params.serial;
}

void Device::updateScript(QString script)
{
    if (m_controller) {
        m_controller->updateScript(script);
    }
}

void Device::setGameMapEnabled(bool enabled)
{
    if (m_controller) {
        m_controller->setGameMapEnabled(enabled);
    }
}

QString Device::getForegroundPackage()
{
    return m_lastForegroundPackage;
}

QJsonObject Device::runLatencyDiagnostics(int probes, int timeoutMs, QString *error)
{
    if (error) {
        error->clear();
    }
    if (probes < 0) {
        probes = 0;
    }
    if (probes > 100) {
        probes = 100;
    }
    if (timeoutMs < 100) {
        timeoutMs = 100;
    }
    if (timeoutMs > 10000) {
        timeoutMs = 10000;
    }

    QJsonObject host;
    if (m_controller) {
        host = m_controller->hostLatencyReport();
    }

    QVector<qint64> rttNs;
    QString loopbackError;
    if (probes > 0) {
        if (!m_mouse) {
            loopbackError = QStringLiteral("mouse-cursor loopback channel unavailable");
        } else {
            m_mouse->runLoopbackProbe(probes, timeoutMs, &rttNs, &loopbackError);
        }
    }
    const int received = rttNs.size();

    QJsonObject loopback;
    loopback.insert("requested", probes);
    loopback.insert("received", received);
    loopback.insert("lost", probes > received ? (probes - received) : 0);
    loopback.insert("timeoutMs", timeoutMs);
    loopback.insert("rtt", qsc::latencyStatsToJson(qsc::InputLatencyMetrics::summarize(rttNs)));

    QJsonObject report;
    report.insert("host", host);
    report.insert("loopback", loopback);
    if (!loopbackError.isEmpty()) {
        report.insert("error", loopbackError);
        if (error) {
            *error = loopbackError;
        }
    }
    return report;
}

const KeyMap *Device::keyMap() const
{
    if (!m_controller) {
        return nullptr;
    }
    return m_controller->keyMap();
}

void Device::screenshot()
{
    if (!m_decoder) {
        return;
    }

    // screenshot
    m_decoder->peekFrame([this](int width, int height, uint8_t* dataRGB32) {
       saveFrame(width, height, dataRGB32);
    });
}

void Device::showTouch(bool show)
{
    AdbProcess *adb = new qsc::AdbProcess(this);
    if (!adb) {
        return;
    }
    connect(adb, &qsc::AdbProcess::adbProcessResult, this, [this](qsc::AdbProcess::ADB_EXEC_RESULT processResult) {
        if (AdbProcess::AER_SUCCESS_START != processResult) {
            sender()->deleteLater();
        }
    });
    adb->setShowTouchesEnabled(getSerial(), show);

    qInfo() << getSerial() << " show touch " << (show ? "enable" : "disable");
}

// 解析 wm size 的一行，如 "Physical size: 2064x3096" / "Override size: 1080x1920"
static QSize parseWmSizeLine(const QString &line)
{
    const int colon = line.indexOf(QLatin1Char(':'));
    if (colon < 0) {
        return QSize();
    }
    const QStringList wh = line.mid(colon + 1).trimmed().split(QLatin1Char('x'), Qt::SkipEmptyParts);
    if (wh.size() != 2) {
        return QSize();
    }
    bool okW = false;
    bool okH = false;
    const int w = wh.at(0).trimmed().toInt(&okW);
    const int h = wh.at(1).trimmed().toInt(&okH);
    return (okW && okH) ? QSize(w, h) : QSize();
}

void Device::detectDevicePhysicalSize()
{
    auto *adb = new qsc::AdbProcess(this);
    connect(adb, &qsc::AdbProcess::adbProcessResult, this, [this, adb](qsc::AdbProcess::ADB_EXEC_RESULT processResult) {
        if (qsc::AdbProcess::AER_SUCCESS_START == processResult) {
            return;
        }
        if (qsc::AdbProcess::AER_SUCCESS_EXEC != processResult) {
            adb->deleteLater();
            return;
        }

        const QString out = adb->getStdOut();
        adb->deleteLater();

        // wm size 输出形如：
        //   Physical size: 2064x3096
        //   Override size: 1080x1920   (仅当设置过显示尺寸覆盖时才有)
        QSize physical;
        QSize overrideSize;
        const QStringList lines = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            if (line.contains(QStringLiteral("Override size"), Qt::CaseInsensitive)) {
                overrideSize = parseWmSizeLine(line);
            } else if (line.contains(QStringLiteral("Physical size"), Qt::CaseInsensitive)) {
                physical = parseWmSizeLine(line);
            }
        }

        // 优先 Override（实际投屏尺寸），其次 Physical
        const QSize size = overrideSize.isValid() ? overrideSize : physical;
        if (!size.isValid() || !m_controller) {
            qWarning() << "could not detect device physical size from 'wm size':" << out.trimmed();
            return;
        }

        m_controller->setDeviceSize(size);
        qInfo() << "device physical size:" << size;
    });
    adb->execute(getSerial(), { QStringLiteral("shell"), QStringLiteral("wm size") });
}

bool Device::isReversePort(quint16 port)
{
    if (m_server && m_server->isReverse() && port == m_server->getParams().localPort) {
        return true;
    }

    return false;
}

void Device::initSignals()
{
    if (m_mouse) {
        connect(m_mouse, &Mouse::foregroundPackageChanged, this, [this](const QString &packageName) {
            if (packageName.isEmpty() || packageName == m_lastForegroundPackage
                || packageName == QStringLiteral("com.chetbox.mousecursor")) {
                return;
            }
            m_lastForegroundPackage = packageName;
            emit foregroundPackageChanged(m_params.serial, packageName);
        });
    }
    if (m_controller) {
        connect(m_controller, &Controller::grabCursor, this, [this](bool grab){
            for (const auto& item : m_deviceObservers) {
                item->grabCursor(grab);
            }
        });
        connect(m_controller, &Controller::mouseCursorHided, m_mouse, &Mouse::onHideMouseCursor);
        connect(m_controller, &Controller::mouseCursorStyleChanged, m_mouse, &Mouse::onCursorStyleChanged);
        connect(m_controller, &Controller::mouseCursorAttackChanged, m_mouse, &Mouse::onAttackCursorChanged);
        connect(m_controller, &Controller::mouseCursorCtrlChanged, m_mouse, &Mouse::onCtrlCursorChanged);
        connect(m_controller, &Controller::keyMapChanged, this, [this]() { emit keyMapChanged(); });
    }
    if (m_fileHandler) {
        connect(m_fileHandler, &FileHandler::fileHandlerResult, this, [this](FileHandler::FILE_HANDLER_RESULT processResult, bool isApk) {
            QString tipsType = "";
            if (isApk) {
                tipsType = "install apk";
            } else {
                tipsType = "file transfer";
            }
            QString tips;
            if (FileHandler::FAR_IS_RUNNING == processResult) {
                tips = QString("wait current %1 to complete").arg(tipsType);
            }
            if (FileHandler::FAR_SUCCESS_EXEC == processResult) {
                tips = QString("%1 complete, save in %2").arg(tipsType).arg(m_params.pushFilePath);
            }
            if (FileHandler::FAR_ERROR_EXEC == processResult) {
                tips = QString("%1 failed").arg(tipsType);
            }
            qInfo() << tips;
        });
    }

    if (m_server) {
        connect(m_server, &Server::serverStarted, this, [this](bool success, const QString &deviceName, const QSize &size) {
            m_serverStartSuccess = success;
            if (success && m_server && m_controller) {
                // 控制 socket 的读写整体移交到 Controller 的控制线程，避免高频输入回到 GUI 线程
                auto *controlSocket = m_server->takeControlSocket();
                if (controlSocket) {
                    m_controller->attachControlSocket(controlSocket);
                }
            }
            // 投屏连接成功后再启动 mouse-cursor 通道，避免 APK 未就绪时一次性建连失败后不再重试
            if (success && m_mouse) {
                m_mouse->start();
            }
            emit deviceConnected(success, m_params.serial, deviceName, size);
            if (success) {
                double diff = m_startTimeCount.elapsed() / 1000.0;
                qInfo() << QString("server start finish in %1s").arg(diff).toStdString().c_str();

                // init recorder
                if (m_recorder) {
                    m_recorder->setFrameSize(size);
                    if (!m_recorder->open()) {
                        qCritical("Could not open recorder");
                    }

                    if (!m_recorder->startRecorder()) {
                        qCritical("Could not start recorder");
                    }
                }

                // init decoder
                if (m_decoder) {
                    m_decoder->open();
                }

                // init stream
                m_stream->installVideoSocket(m_server->removeVideoSocket());
                m_stream->setFrameSize(size);
                m_stream->startDecode();

                // 取设备物理分辨率，作为鼠标移动基准（与视频编码分辨率解耦）
                detectDevicePhysicalSize();

                // 显示界面时才自动息屏（m_params.display）
                if (m_params.closeScreen && m_params.display && m_controller) {
                    m_controller->setScreenPowerMode(ControlMsg::SPM_OFF);
                }
            } else {
                // 回调中可能已触发 disconnectDevice 将 m_server 置空
                if (m_server) {
                    m_server->stop();
                }
            }
        });
        connect(m_server, &Server::serverStoped, this, [this]() {
            disconnectDevice();
            qDebug() << "server process stop";
        });
    }

    if (m_stream) {
        connect(m_stream, &Demuxer::onStreamStop, this, [this]() {
            disconnectDevice();
            qDebug() << "stream thread stop";
        });
        connect(m_stream, &Demuxer::getFrame, this, [this](AVPacket *packet) {
            if (m_decoder && !m_decoder->push(packet)) {
                qCritical("Could not send packet to decoder");
            }

            if (m_recorder && !m_recorder->push(packet)) {
                qCritical("Could not send packet to recorder");
            }
        }, Qt::DirectConnection);
        connect(m_stream, &Demuxer::getConfigFrame, this, [this](AVPacket *packet) {
            if (m_recorder && !m_recorder->push(packet)) {
                qCritical("Could not send config packet to recorder");
            }
        }, Qt::DirectConnection);
    }

    if (m_mouse) {
        connect(this, &Device::onMouseEvent, m_mouse, &Mouse::onMouseEvent);
    }

    if (m_decoder) {
        connect(m_decoder, &Decoder::updateFPS, this, [this](quint32 fps) {
            for (const auto& item : m_deviceObservers) {
                item->updateFPS(fps);
            }
        });
    }
}

bool Device::connectDevice()
{
    if (!m_server || m_serverStartSuccess) {
        return false;
    }

    // fix: macos cant recv finished signel, timer is ok
    QTimer::singleShot(0, this, [this]() {
        m_startTimeCount.start();
        // max size support 480p 720p 1080p 设备原生分辨率
        // support wireless connect, example:
        //m_server->start("192.168.0.174:5555", 27183, m_maxSize, m_bitRate, "");
        // only one devices, serial can be null
        // mark: crop input format: "width:height:x:y" or "" for no crop, for example: "100:200:0:0"
        Server::ServerParams params;
        params.serverLocalPath = m_params.serverLocalPath;
        params.serverRemotePath = m_params.serverRemotePath;
        params.serial = m_params.serial;
        params.localPort = m_params.localPort;
        params.maxSize = m_params.maxSize;
        params.bitRate = m_params.bitRate;
        params.maxFps = m_params.maxFps;
        params.useReverse = m_params.useReverse;
        params.lockVideoOrientation = m_params.lockVideoOrientation;
        params.stayAwake = m_params.stayAwake;
        params.serverVersion = m_params.serverVersion;
        params.logLevel = m_params.logLevel;
        params.codecOptions = m_params.codecOptions;
        params.codecName = m_params.codecName;
        params.scid = m_params.scid;

        params.crop = "";
        params.control = true;
        m_server->start(params);
    });

    return true;
}

void Device::disconnectDevice()
{
    if (!m_server) {
        return;
    }
    if (m_controller) {
        m_controller->closeControlSocket();
    }
    m_server->stop();
    m_server->deleteLater();
    m_server = Q_NULLPTR;

    if (m_stream) {
        m_stream->stopDecode();
    }

    if (m_mouse) {
        m_mouse->stopCapture();
    }

    // server must stop before decoder, because decoder block main thread
    if (m_decoder) {
        m_decoder->close();
    }

    if (m_recorder) {
        if (m_recorder->isRunning()) {
            m_recorder->stopRecorder();
            m_recorder->wait();
        }
        m_recorder->close();
    }

    if (m_serverStartSuccess) {
        emit deviceDisconnected(m_params.serial);
    }
    m_serverStartSuccess = false;
}

void Device::postGoBack()
{
    if (!m_controller) {
        return;
    }
    m_controller->postGoBack();

    for (const auto& item : m_deviceObservers) {
        item->postGoBack();
    }
}

void Device::postGoHome()
{
    if (!m_controller) {
        return;
    }
    m_controller->postGoHome();

    for (const auto& item : m_deviceObservers) {
        item->postGoHome();
    }
}

void Device::postGoMenu()
{
    if (!m_controller) {
        return;
    }
    m_controller->postGoMenu();

    for (const auto& item : m_deviceObservers) {
        item->postGoMenu();
    }
}

void Device::postAppSwitch()
{
    if (!m_controller) {
        return;
    }
    m_controller->postAppSwitch();

    for (const auto& item : m_deviceObservers) {
        item->postAppSwitch();
    }
}

void Device::postPower()
{
    if (!m_controller) {
        return;
    }
    m_controller->postPower();

    for (const auto& item : m_deviceObservers) {
        item->postPower();
    }
}

void Device::postVolumeUp()
{
    if (!m_controller) {
        return;
    }
    m_controller->postVolumeUp();

    for (const auto& item : m_deviceObservers) {
        item->postVolumeUp();
    }
}

void Device::postVolumeDown()
{
    if (!m_controller) {
        return;
    }
    m_controller->postVolumeDown();

    for (const auto& item : m_deviceObservers) {
        item->postVolumeDown();
    }
}

void Device::postCopy()
{
    if (!m_controller) {
        return;
    }
    m_controller->copy();

    for (const auto& item : m_deviceObservers) {
        item->postCopy();
    }
}

void Device::postCut()
{
    if (!m_controller) {
        return;
    }
    m_controller->cut();

    for (const auto& item : m_deviceObservers) {
        item->postCut();
    }
}

void Device::setScreenPowerMode(bool open)
{
    if (!m_controller) {
        return;
    }
    ControlMsg::ScreenPowerMode mode{};
    if (open) {
        mode = ControlMsg::SPM_NORMAL;
    } else {
        mode = ControlMsg::SPM_OFF;
    }
    m_controller->setScreenPowerMode(mode);

    for (const auto& item : m_deviceObservers) {
        item->setScreenPowerMode(open);
    }
}

void Device::expandNotificationPanel()
{
    if (!m_controller) {
        return;
    }
    m_controller->expandNotificationPanel();

    for (const auto& item : m_deviceObservers) {
        item->expandNotificationPanel();
    }
}

void Device::collapsePanel()
{
    if (!m_controller) {
        return;
    }
    m_controller->collapsePanel();

    for (const auto& item : m_deviceObservers) {
        item->collapsePanel();
    }
}

void Device::postBackOrScreenOn(bool down)
{
    if (!m_controller) {
        return;
    }
    m_controller->postBackOrScreenOn(down);

    for (const auto& item : m_deviceObservers) {
        item->postBackOrScreenOn(down);
    }
}

void Device::postTextInput(QString &text)
{
    if (!m_controller) {
        return;
    }
    m_controller->postTextInput(text);

    for (const auto& item : m_deviceObservers) {
        item->postTextInput(text);
    }
}

void Device::requestDeviceClipboard()
{
    if (!m_controller) {
        return;
    }
    m_controller->requestDeviceClipboard();

    for (const auto& item : m_deviceObservers) {
        item->requestDeviceClipboard();
    }
}

void Device::setDeviceClipboard(bool pause)
{
    if (!m_controller) {
        return;
    }
    m_controller->setDeviceClipboard(pause);

    for (const auto& item : m_deviceObservers) {
        item->setDeviceClipboard(pause);
    }
}

void Device::clipboardPaste()
{
    if (!m_controller) {
        return;
    }
    m_controller->clipboardPaste();

    for (const auto& item : m_deviceObservers) {
        item->clipboardPaste();
    }
}

void Device::pushFileRequest(const QString &file, const QString &devicePath)
{
    if (!m_fileHandler) {
        return;
    }
    m_fileHandler->onPushFileRequest(getSerial(), file, devicePath);

    for (const auto& item : m_deviceObservers) {
        item->pushFileRequest(file, devicePath);
    }
}

void Device::installApkRequest(const QString &apkFile)
{
    if (!m_fileHandler) {
        return;
    }
    m_fileHandler->onInstallApkRequest(getSerial(), apkFile);

    for (const auto& item : m_deviceObservers) {
        item->installApkRequest(apkFile);
    }
}

void Device::rawMouseEvent(int dx, int dy, DWORD buttons){
    if (!m_controller) {
        return;
    }
    if ((dx != 0 || dy != 0) && m_mouse) {
        // 游戏视角映射使用原始鼠标输入，隐藏光标模式下据此刷新设备端指针活动
        m_mouse->notifyMouseActivity();
    }
    m_controller->rawMouseEvent(dx, dy, buttons);
    for (const auto& item : m_deviceObservers) {
        item->rawMouseEvent(dx, dy, buttons);
    }
}
void Device::activated(bool isActive){
    if (!m_controller) {
        return;
    }
    m_controller->activated(isActive);
    for (const auto& item : m_deviceObservers) {
        item->activated(isActive);
    }
}
void Device::mouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize)
{
    if (!m_controller) {
        return;
    }

    m_controller->mouseEvent(from, frameSize, showSize);
    emit onMouseEvent(from, frameSize, showSize);

    for (const auto& item : m_deviceObservers) {
        item->mouseEvent(from, frameSize, showSize);
    }
}

void Device::wheelEvent(const QWheelEvent *from, const QSize &frameSize, const QSize &showSize)
{
    if (!m_controller) {
        return;
    }
    m_controller->wheelEvent(from, frameSize, showSize);
    for (const auto& item : m_deviceObservers) {
        item->wheelEvent(from, frameSize, showSize);
    }
}

void Device::keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize)
{
    if (!m_controller) {
        return;
    }
    m_controller->keyEvent(from, frameSize, showSize);

    for (const auto& item : m_deviceObservers) {
        item->keyEvent(from, frameSize, showSize);
    }
}

bool Device::isCurrentCustomKeymap()
{
    if (!m_controller) {
        return false;
    }
    return m_controller->isCurrentCustomKeymap();
}

bool Device::needsRawMouseInput()
{
    if (!m_controller) {
        return false;
    }
    return m_controller->needsRawMouseInput();
}

bool Device::saveFrame(int width, int height, uint8_t* dataRGB32)
{
    if (!dataRGB32) {
        return false;
    }

    QImage rgbImage(dataRGB32, width, height, QImage::Format_RGB32);

    // save
    QString absFilePath;
    QString fileDir(m_params.recordPath);
    if (fileDir.isEmpty()) {
        qWarning() << "please select record save path!!!";
        return false;
    }
    QDateTime dateTime = QDateTime::currentDateTime();
    QString fileName = dateTime.toString("_yyyyMMdd_hhmmss_zzz");
    fileName = m_params.serial + fileName + ".png";
    QDir dir(fileDir);
    absFilePath = dir.absoluteFilePath(fileName);
    int ret = rgbImage.save(absFilePath, "PNG", 100);
    if (!ret) {
        return false;
    }

    qInfo() << "screenshot save to " << absFilePath;
    return true;
}

}
