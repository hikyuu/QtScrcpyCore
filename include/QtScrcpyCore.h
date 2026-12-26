#pragma once
#include <QJsonObject>
#include <QMouseEvent>
#include <QPointer>
#include <QStringList>

#include <memory>

#include "QtScrcpyCoreDef.h"
#ifdef Q_OS_WIN32
#include "../util/winutils.h"
#endif

class KeyMap;

namespace qsc
{
    // 一帧 YUV 数据的只读引用：owner 持有底层 AVFrame 的引用计数，
    // 观察者可拷贝 owner 把帧交给其他线程读取，释放最后一个 owner 后底层缓冲才会回收。
    struct VideoFrame
    {
        int width = 0;
        int height = 0;
        const uint8_t *dataY = nullptr;
        const uint8_t *dataU = nullptr;
        const uint8_t *dataV = nullptr;
        int linesizeY = 0;
        int linesizeU = 0;
        int linesizeV = 0;
        std::shared_ptr<void> owner;
    };

    class DeviceObserver
    {
    protected:
        DeviceObserver() {}
        virtual ~DeviceObserver() {}

    public:
        virtual void onFrame(const VideoFrame &frame)
        {
            Q_UNUSED(frame);
        }
        virtual void updateFPS(quint32 fps)
        {
            Q_UNUSED(fps);
        }
        virtual void grabCursor(bool grab)
        {
            Q_UNUSED(grab);
        }

        virtual void mouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize)
        {
            Q_UNUSED(from);
            Q_UNUSED(frameSize);
            Q_UNUSED(showSize);
        }
        virtual void wheelEvent(const QWheelEvent *from, const QSize &frameSize, const QSize &showSize)
        {
            Q_UNUSED(from);
            Q_UNUSED(frameSize);
            Q_UNUSED(showSize);
        }
        virtual void keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize)
        {
            Q_UNUSED(from);
            Q_UNUSED(frameSize);
            Q_UNUSED(showSize);
        }

        virtual void rawMouseEvent(int dx, int dy, DWORD buttons)
        {
            Q_UNUSED(dx);
            Q_UNUSED(dy);
            Q_UNUSED(buttons);
        }

        virtual void activated(bool isActive)
        {
            Q_UNUSED(isActive);
        }

        virtual void postGoBack() {}
        virtual void postGoHome() {}
        virtual void postGoMenu() {}
        virtual void postAppSwitch() {}
        virtual void postPower() {}
        virtual void postVolumeUp() {}
        virtual void postVolumeDown() {}
        virtual void postCopy() {}
        virtual void postCut() {}
        virtual void setScreenPowerMode(bool open)
        {
            Q_UNUSED(open);
        }
        virtual void expandNotificationPanel() {}
        virtual void collapsePanel() {}
        virtual void postBackOrScreenOn(bool down)
        {
            Q_UNUSED(down);
        }
        virtual void postTextInput(QString &text)
        {
            Q_UNUSED(text);
        }
        virtual void requestDeviceClipboard() {}
        virtual void setDeviceClipboard(bool pause = true)
        {
            Q_UNUSED(pause);
        }
        virtual void clipboardPaste() {}
        virtual void pushFileRequest(const QString &file, const QString &devicePath)
        {
            Q_UNUSED(file);
            Q_UNUSED(devicePath);
        }
        virtual void installApkRequest(const QString &apkFile)
        {
            Q_UNUSED(apkFile);
        }
        virtual void screenshot() {}
        virtual void showTouch(bool show)
        {
            Q_UNUSED(show);
        }
    };

    class IDevice : public QObject
    {
        Q_OBJECT
    public:
        IDevice(QObject *parent = nullptr) : QObject(parent) {}
        virtual ~IDevice() {}

    signals:
        void deviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size);
        void deviceDisconnected(QString serial);
        // Android 端回传的前台应用包名（需要 mouse-cursor APK 支持订阅）
        void foregroundPackageChanged(const QString &serial, const QString &packageName);
        // 当前键位脚本被替换/即将失效（转换器重建或销毁）时发出；
        // 观察者不得在收到此信号后继续持有旧的 keyMap() 指针
        void keyMapChanged();

    public:
        virtual void setUserData(void *data) = 0;
        virtual void *getUserData() = 0;
        virtual void registerDeviceObserver(DeviceObserver *observer) = 0;
        virtual void deRegisterDeviceObserver(DeviceObserver *observer) = 0;

        virtual bool connectDevice() = 0;
        virtual void disconnectDevice() = 0;

        virtual void activated(bool isActive) = 0;
        virtual void rawMouseEvent(int dx, int dy, DWORD buttons) = 0;
        virtual void mouseEvent(const QMouseEvent *from, const QSize &frameSize, const QSize &showSize) = 0;
        virtual void wheelEvent(const QWheelEvent *from, const QSize &frameSize, const QSize &showSize) = 0;
        virtual void keyEvent(const QKeyEvent *from, const QSize &frameSize, const QSize &showSize) = 0;

        virtual void postGoBack() = 0;
        virtual void postGoHome() = 0;
        virtual void postGoMenu() = 0;
        virtual void postAppSwitch() = 0;
        virtual void postPower() = 0;
        virtual void postVolumeUp() = 0;
        virtual void postVolumeDown() = 0;
        virtual void postCopy() = 0;
        virtual void postCut() = 0;
        virtual void setScreenPowerMode(bool open) = 0;
        virtual void expandNotificationPanel() = 0;
        virtual void collapsePanel() = 0;
        virtual void postBackOrScreenOn(bool down) = 0;
        virtual void postTextInput(QString &text) = 0;
        virtual void requestDeviceClipboard() = 0;
        virtual void setDeviceClipboard(bool pause = true) = 0;
        virtual void clipboardPaste() = 0;
        virtual void pushFileRequest(const QString &file, const QString &devicePath = "") = 0;
        virtual void installApkRequest(const QString &apkFile) = 0;

        virtual void screenshot() = 0;
        virtual void showTouch(bool show) = 0;

        virtual bool isReversePort(quint16 port) = 0;
        virtual const QString &getSerial() = 0;

        virtual void updateScript(QString script) = 0;
        virtual bool isCurrentCustomKeymap() = 0;
        // 当前转换器持有的已解析键位脚本（只读，生命周期与转换器一致，
        // 脚本切换/设备销毁时通过 keyMapChanged 失效）；普通模式返回 nullptr。
        virtual const KeyMap *keyMap() const
        {
            return nullptr;
        }
        // 当前是否真正需要系统原始鼠标输入（游戏视角鼠标移动映射）。
        // 供 UI 侧过滤高频 WM_INPUT，避免在无需求时反复读取/构造数据。
        virtual bool needsRawMouseInput()
        {
            return false;
        }
        virtual void setGameMapEnabled(bool enabled) = 0;
        virtual QString getForegroundPackage() = 0;
        // 采集键鼠/控制消息阶段时延，并按需执行 probes 次设备侧控制通道回环探测
        virtual QJsonObject runLatencyDiagnostics(int probes, int timeoutMs, QString *error)
        {
            Q_UNUSED(probes);
            Q_UNUSED(timeoutMs);
            if (error) {
                *error = QStringLiteral("latency diagnostics not supported");
            }
            return QJsonObject();
        }
    };

    class IDeviceManage : public QObject
    {
        Q_OBJECT
    public:
        static IDeviceManage &getInstance();
        virtual bool connectDevice(DeviceParams params) = 0;
        virtual bool disconnectDevice(const QString &serial) = 0;
        virtual void disconnectAllDevice() = 0;
        virtual QPointer<IDevice> getDevice(const QString &serial) = 0;
        // 当前已发起连接的设备序列号列表（包含尚未连接成功的设备）
        virtual QStringList getConnectedSerials() = 0;

    signals:
        void deviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size);
        void deviceDisconnected(QString serial);
    };

} // namespace qsc
