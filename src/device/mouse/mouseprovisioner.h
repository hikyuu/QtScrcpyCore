#ifndef MOUSEPROVISIONER_H
#define MOUSEPROVISIONER_H

#include "adbprocess.h"
#include <QObject>
#include <QString>
#include <QStringList>
#include <QtGlobal>

class QTimer;

// 设备侧 mouse-cursor 通道的准备与自愈：端口转发、APK 检查/安装/授权/启动、失败重试。
// 不感知 socket worker，只通过 probeRequested() 请求探测，并由 Mouse 回传探测结果。
class MouseProvisioner final : public QObject
{
    Q_OBJECT

public:
    enum State
    {
        StateStopped = 0,
        StateProbing,
        StatePreparing,
        StateConnected,
        StateError,
        StateIncompatible,
    };
    Q_ENUM(State)

    explicit MouseProvisioner(const QString &serial, QObject *parent = nullptr);
    ~MouseProvisioner() override;

    // 建立转发并开始探测流程；端口在 start() 内分配，探测时通过 localPort() 获取
    void start();
    void stop();
    quint16 localPort() const { return m_localPort; }

public slots:
    void onProbeSucceeded();
    // APK 未响应 PING/PONG：判定为版本过旧，放慢重试
    void onProbePingTimeout();
    // 连接失败：按冷却节奏触发 ensureApp（补转发 + 安装/授权/启动 APK）
    void onProbeConnectFailed();
    void onConnectionLost();

signals:
    void probeRequested();
    void stateChanged(MouseProvisioner::State state, const QString &detail);

private slots:
    void onAdbProcessResult(qsc::AdbProcess::ADB_EXEC_RESULT processResult);
    void onAdbTimeout();
    void onRetryTimeout();

private:
    enum AdbStep
    {
        StepNone = 0,
        StepForward,
        StepEnsureForward,
        StepCheckInstalled,
        StepInstall,
        StepGrantOverlay,
        StepGrantUsage,
        StepCheckOverlay,
        StepCheckProcess,
        StepLaunchStart,
        StepLaunchMain,
    };

    enum RetryAction
    {
        RetryNone = 0,
        RetryProbe,
        RetryForward,
    };

    qsc::AdbProcess m_adb;
    QString m_serial;
    QTimer *m_retryTimer = nullptr;
    QTimer *m_adbTimeoutTimer = nullptr;

    State m_state = StateStopped;
    QString m_stateDetail;
    bool m_active = false;
    bool m_forwardInstalled = false;
    bool m_overlayAllowed = false;
    AdbStep m_adbStep = StepNone;
    RetryAction m_retryAction = RetryNone;
    quint16 m_localPort = 0;
    QString m_apkPath;
    qint64 m_lastEnsureMs = -1;
    qint64 m_lastLaunchMs = -1;

    void setState(State state, const QString &detail);
    void startForward();
    void beginProbe();
    void beginEnsureApp();
    void startAdbStep(AdbStep step, const QStringList &args, int timeoutMs);
    void handleAdbStepResult(AdbStep step, bool ok);
    void failEnsure(const QString &reason);
    void scheduleRetry(RetryAction action, int delayMs);
    void removeForwardSync();
    QString briefAdbError();
    static bool isAmStartFailure(bool ok, const QString &output);
    static bool isOverlayAllowed(const QString &appOpsOutput);
    static quint16 allocateFreeLocalPort();
    static QString resolveApkPath();
};

#endif //MOUSEPROVISIONER_H
