#pragma once
#include <QString>
#include <QList>
#include <QJsonObject>
#include <cstdint>

struct ChannelInfo {
    QString name;
    QString zapName;
    QString provider;
    long frequency = 0;
    uint32_t serviceId = 0;
    bool isRadio = false;
    bool isScrambled = false;

    QJsonObject toJson() const;
    static ChannelInfo fromJson(const QJsonObject &obj);
};

class ChannelStorage {
public:
    static QString jsonDbPath();
    static QString dvbConfPath();
    static bool saveChannels(const QList<ChannelInfo> &channels);
    static QList<ChannelInfo> loadChannels();
    static QList<ChannelInfo> parseDvbZapConf(const QString &confPath);
};
