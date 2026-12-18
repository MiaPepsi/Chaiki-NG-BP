#pragma once

#include <QObject>
#include <QWebSocket>
#include <QUrl>

class ButtplugManager : public QObject
{
    Q_OBJECT

public:
    explicit ButtplugManager(QObject *parent = nullptr);

    void ConnectToIntiface();
    void DisconnectFromIntiface();
    bool IsConnected() const;

    // Sends a vibration speed from 0.0 (off) to 1.0 (max)
    void SetVibration(double intensity);

signals:
    void IntifaceConnected();
    void IntifaceDisconnected();

private:
    QWebSocket socket;
    int targetDeviceIndex = -1;
    int msgId = 1;
    double lastIntensity = -1.0;
};