#pragma once
#include <QObject>
#include <QList>
#include <QString>
#include "ChannelModel.h"

struct DvbDevice {
    int adapter = 0;
    int frontend = 0;
    QString name;
    bool supportsT2 = false;
};

class DvbScanner : public QObject {
    Q_OBJECT
public:
    explicit DvbScanner(QObject *parent = nullptr);
    static QList<DvbDevice> detectDevices();

public slots:
    void startBlindScan(int adapter, int frontend, bool includeVhf = false);
    void startCountryScan(int adapter, int frontend, const QString &presetOrPath);
    void stopScan();

signals:
    void progressChanged(int percent, const QString &statusText);
    void muxLocked(uint32_t freqMhz, float snrDb, int signalPercent, int plpId);
    void channelFound(const ChannelInfo &channel);
    void scanFinished(const QList<ChannelInfo> &channels);
    void scanError(const QString &errorMsg);

private:
    void scanFrequency(struct dvb_v5_fe_parms *parms, int adapter, int frontend,
                       uint32_t freqHz, QList<ChannelInfo> &results);
    volatile bool m_abort = false;
};
