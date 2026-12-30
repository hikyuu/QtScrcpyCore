#include "mouseprovisioner.h"
#include "adbprocessimpl.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QProcess>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTimer>

namespace {

const int kRetryProbeDelayMs = 400;
const int kRetryProbeSlowMs = 2000;
const int kEnsureIntervalMs = 1500;
const int kLaunchCooldownMs = 3000;
const int kLaunchSettleMs = 350;
const char kMousePackage[] = "com.chetbox.mousecursor";
const char kMouseApkName[] = "mouse-cursor.apk";

} // namespace

MouseProvisioner::MouseProvisioner(const QString &serial, QObject *parent)
    : QObject(parent), m_serial(serial)
{
    m_retryTimer = new QTimer(this);
    m_retryTimer->setSingleShot(true);
    connect(m_retryTimer, &QTimer::timeout, this, &MouseProvisioner::onRetryTimeout);

    m_adbTimeoutTimer = new QTimer(this);
    m_adbTimeoutTimer->setSingleShot(true);
    connect(m_adbTimeoutTimer, &QTimer::timeout, this, &MouseProvisioner::onAdbTimeout);

    connect(&m_adb, &qsc::AdbProcess::adbProcessResult, this, &MouseProvisioner::onAdbProcessResult);
}

MouseProvisioner::~MouseProvisioner()
{
    stop();
}

void MouseProvisioner::start()
{
    if (m_active) {
        return;
    }
    m_active = true;
    m_forwardInstalled = false;
    m_overlayAllowed = false;
    m_adbStep = StepNone;
    m_retryAction = RetryNone;
    m_lastEnsureMs = -1;
    m_lastLaunchMs = -1;
    m_apkPath = resolveApkPath();
    if (m_apkPath.isEmpty()) {
        qWarning() << "mouse-cursor APK not found, auto install disabled";
    }

    m_localPort = allocateFreeLocalPort();
    if (m_localPort == 0) {
        m_localPort = 9999;
    }
    startForward();
}

void MouseProvisioner::stop()
{
    if (!m_active && !m_forwardInstalled && m_localPort == 0) {
        return;
    }
    m_active = false;
    if (m_retryTimer) {
        m_retryTimer->stop();
    }
    if (m_adbTimeoutTimer) {
        m_adbTimeoutTimer->stop();
    }
    m_adbStep = StepNone;
    m_retryAction = RetryNone;
    if (m_adb.isRunning()) {
        m_adb.kill();
    }
    if (m_forwardInstalled && m_localPort != 0) {
        removeForwardSync();
        m_forwardInstalled = false;
    }
    m_localPort = 0;
    setState(StateStopped, QString());
}

void MouseProvisioner::startForward()
{
    if (!m_active) {
        return;
    }
    setState(StatePreparing, QStringLiteral("建立 mouse-cursor 端口转发"));
    startAdbStep(StepForward,
                 QStringList() << QStringLiteral("forward") << QStringLiteral("tcp:%1").arg(m_localPort)
                               << QStringLiteral("localabstract:mouse-cursor"),
                 3000);
}

void MouseProvisioner::beginProbe()
{
    if (!m_active) {
        return;
    }
    setState(StateProbing, QStringLiteral("探测 mouse-cursor 通道"));
    emit probeRequested();
}

void MouseProvisioner::beginEnsureApp()
{
    if (!m_active) {
        return;
    }
    m_lastEnsureMs = QDateTime::currentMSecsSinceEpoch();
    setState(StatePreparing, QStringLiteral("检查并启动 mouse-cursor APK"));
    // 连接失败也可能是 adb forward 丢失（例如 adb server 重启），先补一次转发
    startAdbStep(StepEnsureForward,
                 QStringList() << QStringLiteral("forward") << QStringLiteral("tcp:%1").arg(m_localPort)
                               << QStringLiteral("localabstract:mouse-cursor"),
                 3000);
}

void MouseProvisioner::startAdbStep(AdbStep step, const QStringList &args, int timeoutMs)
{
    m_adbStep = step;
    m_adbTimeoutTimer->start(timeoutMs);
    m_adb.execute(m_serial, args);
}

void MouseProvisioner::onAdbProcessResult(qsc::AdbProcess::ADB_EXEC_RESULT processResult)
{
    if (!m_active) {
        return;
    }
    if (processResult == qsc::AdbProcess::AER_SUCCESS_START) {
        return;
    }
    if (m_adbStep == StepNone) {
        return;
    }
    const AdbStep step = m_adbStep;
    m_adbStep = StepNone;
    m_adbTimeoutTimer->stop();
    const bool ok = (processResult == qsc::AdbProcess::AER_SUCCESS_EXEC);
    handleAdbStepResult(step, ok);
}

void MouseProvisioner::onAdbTimeout()
{
    if (m_adbStep == StepNone) {
        return;
    }
    const AdbStep step = m_adbStep;
    m_adbStep = StepNone;
    qWarning().noquote() << QString("mouse-cursor[%1] adb timeout at step %2").arg(m_serial).arg(static_cast<int>(step));
    if (m_adb.isRunning()) {
        m_adb.kill();
    }
    handleAdbStepResult(step, false);
}

QString MouseProvisioner::briefAdbError()
{
    QString text = (m_adb.getErrorOut() + QLatin1Char(' ') + m_adb.getStdOut()).trimmed();
    text.replace(QLatin1Char('\n'), QLatin1Char(' '));
    if (text.isEmpty()) {
        text = QStringLiteral("unknown error");
    }
    if (text.size() > 200) {
        text = text.left(200) + QStringLiteral("...");
    }
    return text;
}

bool MouseProvisioner::isAmStartFailure(bool ok, const QString &output)
{
    if (!ok) {
        return true;
    }
    const QString lower = output.toLower();
    return lower.contains(QStringLiteral("error:")) || lower.contains(QStringLiteral("does not exist"))
        || lower.contains(QStringLiteral("unable to find explicit activity")) || lower.contains(QStringLiteral("permission denial"));
}

bool MouseProvisioner::isOverlayAllowed(const QString &appOpsOutput)
{
    static const QRegularExpression allowRe(QStringLiteral("SYSTEM_ALERT_WINDOW\\s*:\\s*allow\\b"),
                                            QRegularExpression::CaseInsensitiveOption);
    return allowRe.match(appOpsOutput).hasMatch();
}

void MouseProvisioner::handleAdbStepResult(AdbStep step, bool ok)
{
    if (!m_active) {
        return;
    }
    const QString out = m_adb.getStdOut();
    const QString err = m_adb.getErrorOut();
    const QString combined = (out + QLatin1Char(' ') + err).trimmed();

    switch (step) {
    case StepForward:
        if (ok) {
            m_forwardInstalled = true;
            beginProbe();
        } else {
            setState(StateError, QStringLiteral("adb forward 失败: ") + briefAdbError());
            scheduleRetry(RetryForward, 1000);
        }
        break;

    case StepEnsureForward:
        if (ok) {
            m_forwardInstalled = true;
            startAdbStep(StepCheckInstalled,
                         QStringList() << QStringLiteral("shell") << QStringLiteral("pm") << QStringLiteral("list")
                                       << QStringLiteral("packages") << QString::fromLatin1(kMousePackage),
                         3000);
        } else {
            failEnsure(QStringLiteral("adb forward 失败: ") + briefAdbError());
        }
        break;

    case StepCheckInstalled: {
        const QString packageLine = QStringLiteral("package:%1").arg(QString::fromLatin1(kMousePackage));
        if (out.contains(packageLine)) {
            startAdbStep(StepGrantOverlay,
                         QStringList() << QStringLiteral("shell") << QStringLiteral("appops") << QStringLiteral("set")
                                       << QString::fromLatin1(kMousePackage) << QStringLiteral("SYSTEM_ALERT_WINDOW")
                                       << QStringLiteral("allow"),
                         3000);
            break;
        }
        if (m_apkPath.isEmpty() || !QFileInfo::exists(m_apkPath)) {
            failEnsure(QStringLiteral("设备未安装 mouse-cursor APK，且本地缺少 ") + QString::fromLatin1(kMouseApkName));
            break;
        }
        setState(StatePreparing, QStringLiteral("安装 mouse-cursor APK"));
        startAdbStep(StepInstall, QStringList() << QStringLiteral("install") << QStringLiteral("-r") << m_apkPath, 240000);
        break;
    }

    case StepInstall:
        if (ok) {
            qInfo().noquote() << QString("mouse-cursor[%1] APK installed").arg(m_serial);
            startAdbStep(StepGrantOverlay,
                         QStringList() << QStringLiteral("shell") << QStringLiteral("appops") << QStringLiteral("set")
                                       << QString::fromLatin1(kMousePackage) << QStringLiteral("SYSTEM_ALERT_WINDOW")
                                       << QStringLiteral("allow"),
                         3000);
        } else {
            failEnsure(QStringLiteral("安装 mouse-cursor APK 失败: ") + briefAdbError());
        }
        break;

    case StepGrantOverlay:
        if (!ok) {
            qWarning().noquote() << QString("mouse-cursor[%1] grant overlay failed: %2").arg(m_serial, briefAdbError());
        }
        startAdbStep(StepGrantUsage,
                     QStringList() << QStringLiteral("shell") << QStringLiteral("appops") << QStringLiteral("set")
                                   << QString::fromLatin1(kMousePackage) << QStringLiteral("GET_USAGE_STATS")
                                   << QStringLiteral("allow"),
                     3000);
        break;

    case StepGrantUsage:
        if (!ok) {
            qWarning().noquote() << QString("mouse-cursor[%1] grant usage stats failed: %2").arg(m_serial, briefAdbError());
        }
        startAdbStep(StepCheckOverlay,
                     QStringList() << QStringLiteral("shell") << QStringLiteral("appops") << QStringLiteral("get")
                                   << QString::fromLatin1(kMousePackage) << QStringLiteral("SYSTEM_ALERT_WINDOW"),
                     3000);
        break;

    case StepCheckOverlay:
        m_overlayAllowed = ok && isOverlayAllowed(out);
        startAdbStep(StepCheckProcess,
                     QStringList() << QStringLiteral("shell") << QStringLiteral("pidof")
                                   << QString::fromLatin1(kMousePackage),
                     3000);
        break;

    case StepCheckProcess: {
        const bool processAlive = ok && !out.trimmed().isEmpty();
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const bool launchCooldownElapsed = (m_lastLaunchMs < 0) || (now - m_lastLaunchMs >= kLaunchCooldownMs);
        if (m_overlayAllowed) {
            if (launchCooldownElapsed) {
                startAdbStep(StepLaunchStart,
                             QStringList() << QStringLiteral("shell") << QStringLiteral("am") << QStringLiteral("start")
                                           << QStringLiteral("-n")
                                           << QStringLiteral("%1/.StartServiceActivity").arg(QString::fromLatin1(kMousePackage)),
                             5000);
            } else {
                scheduleRetry(RetryProbe, kRetryProbeDelayMs);
            }
        } else {
            // 没有悬浮窗权限时只在应用进程未运行时打开 MainActivity 引导授权，
            // 用户已在系统设置页操作时不反复把界面拉到前台
            if (!processAlive && launchCooldownElapsed) {
                startAdbStep(StepLaunchMain,
                             QStringList() << QStringLiteral("shell") << QStringLiteral("am") << QStringLiteral("start")
                                           << QStringLiteral("-n")
                                           << QStringLiteral("%1/.MainActivity").arg(QString::fromLatin1(kMousePackage)),
                             5000);
            } else {
                setState(StatePreparing, QStringLiteral("等待设备授予 mouse-cursor 悬浮窗权限"));
                scheduleRetry(RetryProbe, 800);
            }
        }
        break;
    }

    case StepLaunchStart: {
        if (isAmStartFailure(ok, combined)) {
            qWarning().noquote() << QString("mouse-cursor[%1] StartServiceActivity unavailable, fallback MainActivity: %2")
                                        .arg(m_serial, briefAdbError());
            startAdbStep(StepLaunchMain,
                         QStringList() << QStringLiteral("shell") << QStringLiteral("am") << QStringLiteral("start")
                                       << QStringLiteral("-n")
                                       << QStringLiteral("%1/.MainActivity").arg(QString::fromLatin1(kMousePackage)),
                         5000);
            break;
        }
        m_lastLaunchMs = QDateTime::currentMSecsSinceEpoch();
        setState(StatePreparing, QStringLiteral("已启动 mouse-cursor 服务，等待就绪"));
        scheduleRetry(RetryProbe, kLaunchSettleMs);
        break;
    }

    case StepLaunchMain: {
        if (isAmStartFailure(ok, combined)) {
            failEnsure(QStringLiteral("启动 mouse-cursor APK 失败: ") + briefAdbError());
            break;
        }
        m_lastLaunchMs = QDateTime::currentMSecsSinceEpoch();
        setState(StatePreparing, QStringLiteral("已打开 mouse-cursor APK，等待授权或服务就绪"));
        scheduleRetry(RetryProbe, 500);
        break;
    }

    case StepNone:
    default:
        break;
    }
}

void MouseProvisioner::failEnsure(const QString &reason)
{
    setState(StateError, reason);
    scheduleRetry(RetryProbe, 5000);
}

void MouseProvisioner::scheduleRetry(RetryAction action, int delayMs)
{
    m_retryAction = action;
    m_retryTimer->start(delayMs);
}

void MouseProvisioner::onRetryTimeout()
{
    if (!m_active) {
        return;
    }
    const RetryAction action = m_retryAction;
    m_retryAction = RetryNone;
    if (action == RetryForward) {
        startForward();
    } else if (action == RetryProbe) {
        beginProbe();
    }
}

void MouseProvisioner::onProbeSucceeded()
{
    if (!m_active) {
        return;
    }
    m_retryTimer->stop();
    m_adbTimeoutTimer->stop();
    setState(StateConnected, QStringLiteral("已连接"));
}

void MouseProvisioner::onProbePingTimeout()
{
    if (!m_active) {
        return;
    }
    setState(StateIncompatible, QStringLiteral("APK 版本过旧：未响应 PING/PONG，请更新 mouse-cursor APK"));
    scheduleRetry(RetryProbe, kRetryProbeSlowMs);
}

void MouseProvisioner::onProbeConnectFailed()
{
    if (!m_active) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastEnsureMs < 0 || now - m_lastEnsureMs >= kEnsureIntervalMs) {
        beginEnsureApp();
    } else {
        const qint64 remain = kEnsureIntervalMs - (now - m_lastEnsureMs);
        scheduleRetry(RetryProbe, static_cast<int>(qBound<qint64>(kRetryProbeDelayMs, remain, kEnsureIntervalMs)));
    }
}

void MouseProvisioner::onConnectionLost()
{
    if (!m_active) {
        return;
    }
    qWarning().noquote() << QString("mouse-cursor[%1] connection lost, reconnecting").arg(m_serial);
    setState(StateProbing, QStringLiteral("连接断开，准备重连"));
    scheduleRetry(RetryProbe, kRetryProbeDelayMs);
}

void MouseProvisioner::setState(State state, const QString &detail)
{
    if (m_state == state && m_stateDetail == detail) {
        return;
    }
    m_state = state;
    m_stateDetail = detail;
    emit stateChanged(state, detail);
}

void MouseProvisioner::removeForwardSync()
{
    if (m_serial.isEmpty() || m_localPort == 0) {
        return;
    }
    QProcess process;
    process.start(AdbProcessImpl::getAdbPath(),
                  QStringList() << QStringLiteral("-s") << m_serial << QStringLiteral("forward")
                                << QStringLiteral("--remove") << QStringLiteral("tcp:%1").arg(m_localPort));
    if (!process.waitForFinished(1000)) {
        process.kill();
        process.waitForFinished(500);
    }
}

quint16 MouseProvisioner::allocateFreeLocalPort()
{
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0)) {
        return 0;
    }
    const quint16 port = server.serverPort();
    server.close();
    return port;
}

QString MouseProvisioner::resolveApkPath()
{
    QStringList candidates;
    const QString envPath = QString::fromLocal8Bit(qgetenv("QTSCRCPY_MOUSE_APK_PATH"));
    if (!envPath.isEmpty()) {
        candidates << envPath;
    }
    candidates << QCoreApplication::applicationDirPath() + QLatin1Char('/') + QString::fromLatin1(kMouseApkName);
    candidates << QDir::currentPath() + QLatin1Char('/') + QString::fromLatin1(kMouseApkName);
    for (const QString &candidate : candidates) {
        const QFileInfo info(candidate);
        if (info.isFile()) {
            return info.absoluteFilePath();
        }
    }
    return QString();
}
