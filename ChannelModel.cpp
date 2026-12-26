#include <QDir>
#include "ChannelModel.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QRegularExpression>
#include <QMap>

QJsonObject ChannelInfo::toJson() const {
    return {
        {"name", name},
        {"zapName", zapName},
        {"provider", provider},
        {"frequency", qint64(frequency)},
        {"serviceId", qint64(serviceId)},
        {"isRadio", isRadio},
        {"isScrambled", isScrambled}
    };
}

ChannelInfo ChannelInfo::fromJson(const QJsonObject &o) {
    ChannelInfo c;
    c.name = o["name"].toString();
    c.zapName = o["zapName"].toString(c.name);
    c.provider = o["provider"].toString();
    c.frequency = o["frequency"].toVariant().toLongLong();
    c.serviceId = o["serviceId"].toVariant().toUInt();
    c.isRadio = o["isRadio"].toBool();
    c.isScrambled = o["isScrambled"].toBool();
    return c;
}

QString ChannelStorage::jsonDbPath() { return [](){ QString d = QDir::homePath() + "/.config/QWave"; QDir().mkpath(d); return d + "/channels.json"; }(); }
QString ChannelStorage::dvbConfPath() { return [](){ QString d = QDir::homePath() + "/.config/QWave"; QDir().mkpath(d); return d + "/channels.conf"; }(); }

bool ChannelStorage::saveChannels(const QList<ChannelInfo> &channels) {
    QJsonArray arr;
    for (const auto &c : channels) arr.append(c.toJson());
    QFile f(jsonDbPath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    return true;
}

QList<ChannelInfo> ChannelStorage::loadChannels() {
    QMap<QString, ChannelInfo> uniqueBySid;
    QFile f(jsonDbPath());
    if (!f.open(QIODevice::ReadOnly)) return {};

    QRegularExpression freqPlaceholder(R"(^\d+\.\d+MHz#\d+$)");
    for (const auto &v : QJsonDocument::fromJson(f.readAll()).array()) {
        ChannelInfo c = ChannelInfo::fromJson(v.toObject());
        if (freqPlaceholder.match(c.name).hasMatch()) continue;
        QString key = c.serviceId > 0 ? QString("%1_%2").arg(c.frequency).arg(c.serviceId)
        : QString("%1_%2").arg(c.frequency).arg(c.name);
        uniqueBySid[key] = c;
    }
    return uniqueBySid.values();
}

QList<ChannelInfo> ChannelStorage::parseDvbZapConf(const QString &confPath) {
    QMap<QString, ChannelInfo> uniqueBySid;
    QFile f(confPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};

    QRegularExpression freqPlaceholder(R"(^\d+\.\d+MHz#\d+$)");
    ChannelInfo cur{};
    bool active = false, hasVideo = false, hasAudio = false;

    auto finalize = [&]() {
        if (freqPlaceholder.match(cur.name).hasMatch()) return;
        cur.isRadio = (!hasVideo && hasAudio);
        if (!hasVideo && !hasAudio) cur.isScrambled = true;
        QString key = cur.serviceId > 0 ? QString("%1_%2").arg(cur.frequency).arg(cur.serviceId)
        : QString("%1_%2").arg(cur.frequency).arg(cur.name);
        uniqueBySid[key] = cur;
    };

    while (!f.atEnd()) {
        QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith('[') && line.endsWith(']')) {
            if (active) finalize();
            cur = {};
            cur.name = cur.zapName = line.mid(1, line.length() - 2);
            active = true; hasVideo = false; hasAudio = false;
        } else if (active && line.contains('=')) {
            QString k = line.section('=', 0, 0).trimmed();
            QString v = line.section('=', 1).trimmed();
            if (k == "FREQUENCY") cur.frequency = v.toLong();
            else if (k == "SERVICE_ID") cur.serviceId = v.toUInt();
            else if (k == "PROVIDER") cur.provider = v;
            else if (k == "VIDEO_PID" && v.toInt() > 0) hasVideo = true;
            else if (k == "AUDIO_PID" && v.toInt() > 0) hasAudio = true;
            else if ((k == "SCRAMBLED" && v.toInt() > 0) || k.startsWith("CA_ID") || k.startsWith("CAID")) cur.isScrambled = true;
        }
    }
    if (active) finalize();
    return uniqueBySid.values();
}
