#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QPair>
#include <QProcess>
#include <QRegExp>
#include <QRegularExpression>
#include <QVector>

#include "adbprocessimpl.h"

QString AdbProcessImpl::s_adbPath = "";
extern QString g_adbPath;

namespace {

QStringList splitNonEmpty(const QString &text, const QRegExp &pattern)
{
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    return text.split(pattern, Qt::SkipEmptyParts);
#else
    return text.split(pattern, QString::SkipEmptyParts);
#endif
}

QVector<QPair<QString, QString>> parseDeviceEntries(const QString &output)
{
    QVector<QPair<QString, QString>> entries;
    const QRegExp lineSep(QStringLiteral("\\r?\\n"));
    const QRegExp fieldSep(QStringLiteral("\\s+"));
    const QStringList lines = splitNonEmpty(output, lineSep);
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1String("List of devices"))
            || trimmed.startsWith(QLatin1Char('*'))) {
            continue;
        }
        const QStringList parts = splitNonEmpty(trimmed, fieldSep);
        if (parts.size() >= 2) {
            entries.append(qMakePair(parts.at(0), parts.at(1)));
        }
    }
    return entries;
}

QString extractWlanIPv4(const QString &output)
{
    if (output.isEmpty()) {
        return QString();
    }
    // 多接口输出时优先看 wlan0 段，避免误取 lo / eth0 的地址
    QString text = output;
    const int wlanIndex = text.indexOf(QStringLiteral("wlan0"), 0, Qt::CaseInsensitive);
    if (wlanIndex > 0) {
        text = text.mid(wlanIndex);
    }
    // 兼容旧版 `inet addr:192.168.x.x`、新版 `inet 192.168.x.x` 及带前缀长度 `inet 192.168.x.x/24`
    static const QRegularExpression inetRe(
        QStringLiteral("\\binet\\s+(?:addr:)?(\\d{1,3}(?:\\.\\d{1,3}){3})"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = inetRe.match(text);
    if (!match.hasMatch()) {
        return QString();
    }
    return match.captured(1);
}

} // namespace

AdbProcessImpl::AdbProcessImpl(QObject *parent) : QProcess(parent)
{
    initSignals();
}

AdbProcessImpl::~AdbProcessImpl()
{
    if (isRunning()) {
        close();
    }
}

const QString &AdbProcessImpl::getAdbPath()
{
    if (s_adbPath.isEmpty()) {
        s_adbPath = QString::fromLocal8Bit(qgetenv("QTSCRCPY_ADB_PATH"));
        QFileInfo fileInfo(s_adbPath);
        if (s_adbPath.isEmpty() || !fileInfo.isFile()) {
            s_adbPath = g_adbPath;
        }
        fileInfo = s_adbPath;
        if (s_adbPath.isEmpty() || !fileInfo.isFile()) {
            s_adbPath = QCoreApplication::applicationDirPath() + "/adb";
        }
        qInfo("adb path: %s", QDir(s_adbPath).absolutePath().toUtf8().data());
    }
    return s_adbPath;
}

void AdbProcessImpl::initSignals()
{
    // aboutToQuit not exit event loop, so deletelater is ok
    //connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &AdbProcessImpl::deleteLater);

    connect(this, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished), this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        if (NormalExit == exitStatus && 0 == exitCode) {
            emit adbProcessImplResult(qsc::AdbProcess::AER_SUCCESS_EXEC);
        } else {
            //P7C0218510000537        unauthorized ,手机端此时弹出调试认证，要允许调试
            emit adbProcessImplResult(qsc::AdbProcess::AER_ERROR_EXEC);
        }
        qDebug() << "adb return " << exitCode << "exit status " << exitStatus;
    });

    connect(this, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (QProcess::FailedToStart == error) {
            emit adbProcessImplResult(qsc::AdbProcess::AER_ERROR_MISSING_BINARY);
        } else {
            emit adbProcessImplResult(qsc::AdbProcess::AER_ERROR_START);
            QString err = QString("qprocess start error:%1 %2").arg(program()).arg(arguments().join(" "));
            qCritical() << err.toStdString().c_str();
        }
    });

    connect(this, &QProcess::readyReadStandardError, this, [this]() {
        const QString tmp = QString::fromUtf8(readAllStandardError());
        m_errorOutput += tmp;
        qWarning() << QString("AdbProcessImpl::error:%1").arg(tmp.trimmed()).toStdString().data();
    });

    connect(this, &QProcess::readyReadStandardOutput, this, [this]() {
        const QString tmp = QString::fromUtf8(readAllStandardOutput());
        m_standardOutput += tmp;
        qInfo() << QString("AdbProcessImpl::out:%1").arg(tmp.trimmed()).toStdString().data();
    });

    connect(this, &QProcess::started, this, [this]() { emit adbProcessImplResult(qsc::AdbProcess::AER_SUCCESS_START); });
}

void AdbProcessImpl::execute(const QString &serial, const QStringList &args)
{
    m_standardOutput = "";
    m_errorOutput = "";
    QStringList adbArgs;
    if (!serial.isEmpty()) {
        adbArgs << "-s" << serial;
    }
    adbArgs << args;
    qDebug() << getAdbPath() << adbArgs.join(" ");
    start(getAdbPath(), adbArgs);
}

bool AdbProcessImpl::isRunning()
{
    if (QProcess::NotRunning == state()) {
        return false;
    } else {
        return true;
    }
}

void AdbProcessImpl::setShowTouchesEnabled(const QString &serial, bool enabled)
{
    QStringList adbArgs;
    adbArgs << "shell"
            << "settings"
            << "put"
            << "system"
            << "show_touches";
    adbArgs << (enabled ? "1" : "0");
    execute(serial, adbArgs);
}

QStringList AdbProcessImpl::getDevicesSerialFromStdOut()
{
    // get devices serial by adb devices
    QStringList serials;
    const QVector<QPair<QString, QString>> entries = parseDeviceEntries(m_standardOutput);
    for (const QPair<QString, QString> &entry : entries) {
        if (0 == entry.second.compare(QStringLiteral("device"))) {
            serials << entry.first;
        }
    }
    return serials;
}

QString AdbProcessImpl::getDeviceStateFromStdOut(const QString &serial)
{
    const QVector<QPair<QString, QString>> entries = parseDeviceEntries(m_standardOutput);
    for (const QPair<QString, QString> &entry : entries) {
        if (entry.first == serial) {
            return entry.second;
        }
    }
    return QString();
}

QString AdbProcessImpl::getDeviceIPFromStdOut()
{
    return extractWlanIPv4(m_standardOutput);
}

QString AdbProcessImpl::getDeviceIPByIpFromStdOut()
{
    return extractWlanIPv4(m_standardOutput);
}

QString AdbProcessImpl::getStdOut()
{
    return m_standardOutput;
}

QString AdbProcessImpl::getErrorOut()
{
    return m_errorOutput;
}

void AdbProcessImpl::forward(const QString &serial, quint16 localPort, const QString &deviceSocketName)
{
    QStringList adbArgs;
    adbArgs << "forward";
    adbArgs << QString("tcp:%1").arg(localPort);
    adbArgs << QString("localabstract:%1").arg(deviceSocketName);
    execute(serial, adbArgs);
}

void AdbProcessImpl::forwardRemove(const QString &serial, quint16 localPort)
{
    QStringList adbArgs;
    adbArgs << "forward";
    adbArgs << "--remove";
    adbArgs << QString("tcp:%1").arg(localPort);
    execute(serial, adbArgs);
}

void AdbProcessImpl::reverse(const QString &serial, const QString &deviceSocketName, quint16 localPort)
{
    QStringList adbArgs;
    adbArgs << "reverse";
    adbArgs << QString("localabstract:%1").arg(deviceSocketName);
    adbArgs << QString("tcp:%1").arg(localPort);
    execute(serial, adbArgs);
}

void AdbProcessImpl::reverseRemove(const QString &serial, const QString &deviceSocketName)
{
    QStringList adbArgs;
    adbArgs << "reverse";
    adbArgs << "--remove";
    adbArgs << QString("localabstract:%1").arg(deviceSocketName);
    execute(serial, adbArgs);
}

void AdbProcessImpl::push(const QString &serial, const QString &local, const QString &remote)
{
    QStringList adbArgs;
    adbArgs << "push";
    adbArgs << local;
    adbArgs << remote;
    execute(serial, adbArgs);
}

void AdbProcessImpl::install(const QString &serial, const QString &local)
{
    QStringList adbArgs;
    adbArgs << "install";
    adbArgs << "-r";
    adbArgs << local;
    execute(serial, adbArgs);
}

void AdbProcessImpl::removePath(const QString &serial, const QString &path)
{
    QStringList adbArgs;
    adbArgs << "shell";
    adbArgs << "rm";
    adbArgs << path;
    execute(serial, adbArgs);
}
