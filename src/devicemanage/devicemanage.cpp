#include <QDebug>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>

#include "demuxer.h"
#include "device.h"
#include "devicemanage.h"

namespace qsc
{

#define DM_MAX_DEVICES_NUM 1000

    IDeviceManage &IDeviceManage::getInstance()
    {
        static DeviceManage dm;
        return dm;
    }

    DeviceManage::DeviceManage()
    {
        Demuxer::init();
    }

    DeviceManage::~DeviceManage()
    {
        Demuxer::deInit();
    }

    QPointer<IDevice> DeviceManage::getDevice(const QString &serial)
    {
        if (!m_devices.contains(serial)) {
            return QPointer<IDevice>();
        }
        return m_devices[serial];
    }

    QStringList DeviceManage::getConnectedSerials()
    {
        return m_devices.keys();
    }

    bool DeviceManage::connectDevice(qsc::DeviceParams params)
    {
        if (params.serial.trimmed().isEmpty()) {
            return false;
        }
        if (m_devices.contains(params.serial)) {
            if (!m_devices.value(params.serial).isNull()) {
                return false;
            }
            // 上一次会话在 server 启动成功前就被停止，deviceDisconnected 没发出，
            // 这里会残留一个空指针条目；直接丢弃，否则该设备将永远无法再启动
            m_devices.remove(params.serial);
        }
        if (DM_MAX_DEVICES_NUM < m_devices.size()) {
            qInfo("over the maximum number of connections");
            return false;
        }
        /*
    // 没有必要分配端口，都用27183即可，连接建立以后server会释放监听的
    quint16 port = 0;
    if (params.useReverse) {
         port = getFreePort();
        if (0 == port) {
            qInfo("no port available, automatically switch to forward");
            params.useReverse = false;
        } else {
            params.localPort = port;
            qInfo("free port %d", port);
        }
    }
    */
        IDevice *device = new Device(params);
        connect(device, &Device::deviceConnected, this, &DeviceManage::onDeviceConnected);
        connect(device, &Device::deviceDisconnected, this, &DeviceManage::onDeviceDisconnected);

        if (!device->connectDevice()) {
            delete device;
            return false;
        }
        m_devices[params.serial] = device;
        return true;
    }

    bool DeviceManage::disconnectDevice(const QString &serial)
    {
        bool ret = false;
        if (!serial.isEmpty() && m_devices.contains(serial)) {
            // 先从表里移除，避免 Device 析构发出 deviceDisconnected 后
            // removeDevice() 又对正在析构的对象调用 deleteLater()
            QPointer<IDevice> device = m_devices.take(serial);
            if (device) {
                delete device.data();
                ret = true;
            }
        }
        return ret;
    }

    void DeviceManage::disconnectAllDevice()
    {
        const QStringList serials = m_devices.keys();
        for (const QString &serial : serials) {
            if (!m_devices.contains(serial)) {
                continue;
            }
            QPointer<IDevice> device = m_devices.take(serial);
            if (device) {
                delete device.data();
            }
        }
        m_devices.clear();
    }

    void DeviceManage::onDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size)
    {
        emit deviceConnected(success, serial, deviceName, size);
        if (!success) {
            removeDevice(serial);
        }
    }

    void DeviceManage::onDeviceDisconnected(QString serial)
    {
        emit deviceDisconnected(serial);
        removeDevice(serial);
    }

    quint16 DeviceManage::getFreePort()
    {
        quint16 port = m_localPortStart;
        while (port < m_localPortStart + DM_MAX_DEVICES_NUM) {
            bool used = false;
            QMapIterator<QString, QPointer<IDevice>> i(m_devices);
            while (i.hasNext()) {
                i.next();
                auto device = i.value();
                if (device && device->isReversePort(port)) {
                    used = true;
                    break;
                }
            }
            if (!used) {
                return port;
            }
            port++;
        }
        return 0;
    }

    void DeviceManage::removeDevice(const QString &serial)
    {
        if (!serial.isEmpty() && m_devices.contains(serial)) {
            QPointer<IDevice> device = m_devices.take(serial);
            if (device) {
                device->deleteLater();
            }
        }
    }

} // namespace qsc
