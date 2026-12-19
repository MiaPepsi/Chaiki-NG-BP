#include "buttplugmanager.h"

#include <QDebug>
#include <QAbstractSocket>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QTimer>
#include <QtMath>
#include <algorithm>

static bool isGamepadDevice(const QString &name)
{
    return name.contains("DualSense", Qt::CaseInsensitive) ||
           name.contains("DualShock", Qt::CaseInsensitive) ||
           name.contains("Xbox", Qt::CaseInsensitive) ||
           name.contains("Controller", Qt::CaseInsensitive) ||
           name.contains("Gamepad", Qt::CaseInsensitive);
}

ButtplugManager::ButtplugManager(QObject *parent)
    : QObject(parent)
{
    connect(&socket, &QWebSocket::connected, this, [this]() {
        qWarning() << "[Buttplug] Connected to Intiface Central! Sending ServerInfo handshake...";

        socket.sendTextMessage(QString(R"([{"RequestServerInfo":{"Id":%1,"ClientName":"chiaki-ng","MessageVersion":3}}])")
                                   .arg(msgId++));

        emit IntifaceConnected();
    });

    connect(&socket, &QWebSocket::disconnected, this, [this]() {

    qWarning() << "[Buttplug] Disconnected from Intiface Central";

    if(targetDeviceIndex >= 0)
    {
        emit DeviceDisconnected(targetDeviceName);
    }

    targetDeviceIndex = -1;
    targetDeviceName.clear();
    lastIntensity = -1.0;

    emit IntifaceDisconnected();
});

    connect(&socket, &QWebSocket::errorOccurred, this,
        [this](QAbstractSocket::SocketError error) {
    Q_UNUSED(error);

    QString message = socket.errorString();

    qWarning() << "[Buttplug] Connection error:" << message;

    emit IntifaceConnectionError(message);
});

    connect(&socket, &QWebSocket::textMessageReceived, this, [this](const QString &message) {
        qWarning() << "[Buttplug] Intiface ->" << message;

        QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8());
        if(!doc.isArray())
            return;

        for(const QJsonValue &val : doc.array())
        {
            QJsonObject obj = val.toObject();


// Handle device removal notifications
		if(obj.contains("DeviceRemoved"))
			{
    			QJsonObject removed = obj["DeviceRemoved"].toObject();

   	 		int removedIndex = removed["DeviceIndex"].toInt(-1);

    			if(removedIndex == targetDeviceIndex)
   			 {
       			 qWarning() << "[Buttplug] Target device disconnected:"
                  		 << targetDeviceName;

       				 emit DeviceDisconnected(targetDeviceName);

       				 targetDeviceIndex = -1;
       				 targetDeviceName.clear();
      				  lastIntensity = -1.0;
   			 }

    			continue;
		}


            if(obj.contains("ServerInfo"))
            {
                qWarning() << "[Buttplug] Handshake complete! Requesting devices...";
                socket.sendTextMessage(QString(R"([{"RequestDeviceList":{"Id":%1}}])").arg(msgId++));
                socket.sendTextMessage(QString(R"([{"StartScanning":{"Id":%1}}])").arg(msgId++));
            }

            QJsonArray candidates;
            if(obj.contains("DeviceList"))
                candidates = obj["DeviceList"].toObject()["Devices"].toArray();
            else if(obj.contains("DeviceAdded"))
                candidates.append(obj["DeviceAdded"].toObject());

            for(const QJsonValue &devVal : candidates)
            {
                QJsonObject deviceObj = devVal.toObject();
                QString devName = deviceObj["DeviceName"].toString();
                int foundIndex = deviceObj["DeviceIndex"].toInt(-1);

                // Ignore gamepads (DualSense, Xbox, etc.) so we only target actual toys
                if(isGamepadDevice(devName))
                {
                    qWarning() << "[Buttplug] Skipping gamepad device:" << devName << "Index:" << foundIndex;
                    continue;
                }

                if(foundIndex >= 0 && targetDeviceIndex != foundIndex)
                {
                    targetDeviceIndex = foundIndex;

			targetDeviceName = devName;

			emit DeviceConnected(targetDeviceName);


                    qWarning() << "[Buttplug] Locked onto target device:" << devName << "Index:" << targetDeviceIndex;

                    // 1-second confirmation buzz
                    SetVibration(0.6);
                    QTimer::singleShot(1000, this, [this]() { SetVibration(0.0); });
                    break;
                }
            }
        }
    });
}

void ButtplugManager::ConnectToIntiface()
{
    if(socket.state() != QAbstractSocket::UnconnectedState)
        return;

    qWarning() << "[Buttplug] Connecting to Intiface Central...";
    socket.open(QUrl("ws://127.0.0.1:12345"));
}

void ButtplugManager::DisconnectFromIntiface()
{
    if(IsConnected() && targetDeviceIndex >= 0)
        SetVibration(0.0);
    socket.close();
}

bool ButtplugManager::IsConnected() const
{
    return socket.state() == QAbstractSocket::ConnectedState;
}

void ButtplugManager::SetVibration(double intensity)
{
    if(!IsConnected() || targetDeviceIndex < 0)
        return;

    double clamped = std::clamp(intensity, 0.0, 1.0);

    if(clamped > 0.0 && qAbs(clamped - lastIntensity) < 0.05)
        return;
    if(clamped == 0.0 && lastIntensity == 0.0)
        return;

    lastIntensity = clamped;

    QString cmd = QString(R"([{"ScalarCmd":{"Id":%1,"DeviceIndex":%2,"Scalars":[{"Index":0,"Scalar":%3,"ActuatorType":"Vibrate"}]}}])")
                      .arg(msgId++)
                      .arg(targetDeviceIndex)
                      .arg(clamped, 0, 'f', 2);

    socket.sendTextMessage(cmd);
}
