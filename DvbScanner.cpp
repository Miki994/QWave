#include "DvbScanner.h"
#include <QFile>
#include <QTextStream>
#include <QRegularExpression>
#include <QProcess>
#include <QThread>
#include <libdvbv5/dvb-fe.h>

DvbScanner::DvbScanner(QObject *parent) : QObject(parent) {}

QList<DvbDevice> DvbScanner::detectDevices() {
    QList<DvbDevice> devices;
    for (int a = 0; a < 4; ++a) {
        for (int f = 0; f < 4; ++f) {
            if (auto *parms = dvb_fe_open(a, f, 0, 0)) {
                bool t2 = false;
                for (unsigned int i = 0; i < parms->num_systems; ++i)
                    if (parms->systems[i] == SYS_DVBT2) t2 = true;
                    devices.append({a, f, QString::fromUtf8(parms->info.name), t2});
                dvb_fe_close(parms);
            }
        }
    }
    return devices;
}

void DvbScanner::stopScan() { m_abort = true; }

static QString mapEtvName(const QString &raw, uint32_t sid) {
    if (!raw.contains("MHz#")) return raw;
    static const QMap<uint32_t, QString> names = {
        {1001, "RTS 1"}, {1002, "RTS 2"}, {1003, "PINK"},
        {1004, "TV B92"}, {1005, "PRVA"}, {1006, "HAPPY"},
        {1007, "RTS 3"}, {1008, "INFO"},
        {1041, "RADIO BG 1"}, {1042, "RADIO BG 2"}, {1043, "RADIO BG 202"}
    };
    return names.value(sid, raw);
}

void DvbScanner::startBlindScan(int adapter, int frontend, bool includeVhf) {
    m_abort = false;
    QProcess::execute("killall", {"-9", "dvbv5-zap"});
    QList<ChannelInfo> results;
    QList<uint32_t> freqsHz;

    if (includeVhf) {
        for (int ch = 5; ch <= 12; ++ch)
            freqsHz.append((177500 + (ch - 5) * 7000) * 1000);
    }
    for (int ch = 21; ch <= 48; ++ch)
        freqsHz.append((474 + (ch - 21) * 8) * 1000000);

    for (int i = 0; i < freqsHz.size() && !m_abort; ++i) {
        uint32_t fHz = freqsHz.value(i);
        uint32_t mhz = fHz / 1000000;
        int chNum = (mhz >= 474) ? (21 + (mhz - 474) / 8) : (5 + (mhz - 177) / 7);
        emit progressChanged((i * 100) / freqsHz.size(), QString("Blind Scan: %1 MHz (Ch E%2)...").arg(mhz).arg(chNum));
        scanFrequency(nullptr, adapter, frontend, fHz, results);
    }

    int tv = 0, rad = 0;
    for (const auto &c : results) c.isRadio ? rad++ : tv++;
    emit progressChanged(100, QString("Blind Scan završen! TV: %1 | Radio: %2").arg(tv).arg(rad));
    emit scanFinished(results);
}

void DvbScanner::startCountryScan(int adapter, int frontend, const QString &presetOrPath) {
    m_abort = false;
    QProcess::execute("killall", {"-9", "dvbv5-zap"});
    QList<ChannelInfo> results;
    QList<uint32_t> freqsMhz;

    if (presetOrPath.startsWith("PRESET:")) {
        freqsMhz = ChannelStorage::loadMuxPresets().value(presetOrPath.mid(7));
    } else {
        QFile file(presetOrPath);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QRegularExpression rx(R"(FREQUENCY\s*=\s*(\d+))");
            QTextStream in(&file);
            while (!in.atEnd()) {
                auto m = rx.match(in.readLine());
                if (m.hasMatch()) {
                    uint32_t mhz = m.captured(1).toUInt() / 1000000;
                    if (!freqsMhz.contains(mhz)) freqsMhz.append(mhz);
                }
            }
        }
    }

    if (freqsMhz.isEmpty()) {
        emit scanError("Nema frekvencija u mux_presets.json za izabrani region.");
        emit scanFinished(results);
        return;
    }

    for (int i = 0; i < freqsMhz.size() && !m_abort; ++i) {
        uint32_t mhz = freqsMhz.value(i);
        int chNum = (mhz >= 474) ? (21 + (mhz - 474) / 8) : 0;
        emit progressChanged((i * 100) / freqsMhz.size(), QString("Skeniram %1 MHz (UHF Ch E%2)...").arg(mhz).arg(chNum));
        scanFrequency(nullptr, adapter, frontend, mhz * 1000000, results);
    }

    int tv = 0, rad = 0;
    for (const auto &c : results) c.isRadio ? rad++ : tv++;
    emit progressChanged(100, QString("Završeno! Pronađeno TV: %1 | Radio: %2").arg(tv).arg(rad));
    emit scanFinished(results);
}

void DvbScanner::scanFrequency(struct dvb_v5_fe_parms *, int adapter, int frontend,
                               uint32_t freqHz, QList<ChannelInfo> &results) {
    uint32_t freqMhz = freqHz / 1000000;
    uint32_t bwHz = (freqHz < 300000000) ? 7000000 : 8000000;
    QString netName = "ETV";
    bool anyLock = false;
    int foundHere = 0;

    QString initPath = "/tmp/qwave_scan_init.conf";
    QString outPath = "/tmp/qwave_scan_out.conf";

    for (int plp = 0; plp <= 1 && !m_abort; ++plp) {
        if (plp == 1 && foundHere >= 12) break;

        QFile::remove(outPath);
        QFile initFile(initPath);
        if (!initFile.open(QIODevice::WriteOnly | QIODevice::Text)) continue;
        {
            QTextStream out(&initFile);
            out << QChar(91) << "MUX_" << freqMhz << "_P" << plp << QChar(93) << "\n"
            << "\tDELIVERY_SYSTEM = DVBT2\n"
            << "\tFREQUENCY = " << freqHz << "\n"
            << "\tBANDWIDTH_HZ = " << bwHz << "\n"
            << "\tSTREAM_ID = " << plp << "\n\n";
        }
        initFile.close();

        QProcess proc;
        proc.start("dvbv5-scan", {
            "-a", QString::number(adapter),
                   "-f", QString::number(frontend),
                   "-T", "5",
                   "-o", outPath,
                   initPath
        });

        if (!proc.waitForStarted(2000)) {
            emit scanError("Nije pronađen sistemski alat 'dvbv5-scan' (v4l-utils).");
            return;
        }
        while (proc.state() != QProcess::NotRunning) {
            if (m_abort) { proc.kill(); return; }
            proc.waitForFinished(150);
        }

        QString log = QString::fromUtf8(proc.readAllStandardError() + proc.readAllStandardOutput());
        if (log.contains("ERROR") && !log.contains("Lock")) {
            emit scanError(QString("%1 MHz (PLP %2): %3").arg(freqMhz).arg(plp).arg(log.section("ERROR", 1, 1).trimmed().left(80)));
        }

        int sigPct = qRound(QRegularExpression(R"(Signal=\s*([0-9.]+)%)").match(log).captured(1).toFloat());
        float snrDb = QRegularExpression(R"(C/N=\s*([0-9.]+)dB)").match(log).captured(1).toFloat();
        auto mNet = QRegularExpression(R"(Network\s+Name\s+'([^']+)')").match(log);
        if (mNet.hasMatch()) netName = mNet.captured(1).trimmed();

        if (log.contains("Lock") && snrDb >= 10.0f) {
            anyLock = true;
            emit muxLocked(freqMhz, snrDb, sigPct, plp);
            QThread::msleep(300);
        }

        QFile res(outPath);
        if (!res.open(QIODevice::ReadOnly | QIODevice::Text)) continue;

        ChannelInfo cur;
        QString rawBlock;
        bool inCh = false;

        auto commitChannel = [&]() {
            if (!inCh || cur.name.isEmpty()) return;
            for (const auto &r : results)
                if (r.frequency == cur.frequency && r.serviceId == cur.serviceId) return;

            cur.zapName = cur.name;
            cur.name = mapEtvName(cur.name, cur.serviceId);
            cur.isRadio = (cur.videoPid == 0 && cur.audioPid > 0) || cur.name.startsWith("RADIO", Qt::CaseInsensitive);
            if (cur.serviceId >= 3002 && cur.serviceId <= 3099) cur.isScrambled = true;
            cur.networkName = netName;
            cur.rawDvbv5Block = rawBlock;
            results.append(cur);
            foundHere++;

            ChannelStorage::saveChannels(results);
            emit channelFound(cur);
        };

        QTextStream in(&res);
        while (!in.atEnd()) {
            QString raw = in.readLine();
            QString line = raw.trimmed();
            if (line.startsWith(QChar(91)) && line.endsWith(QChar(93))) {
                commitChannel();
                cur = ChannelInfo();
                cur.name = line.mid(1, line.length() - 2);
                cur.frequency = freqHz;
                cur.deliverySystem = "DVBT2";
                rawBlock = raw + "\n";
                inCh = true;
            } else if (inCh) {
                rawBlock += raw + "\n";
                if (line.contains('=')) {
                    QStringList kv = line.split('=');
                    QString k = kv.value(0).trimmed();
                    QString v = kv.value(1).trimmed();
                    if (k == "SERVICE_ID") cur.serviceId = v.toUInt();
                    else if (k == "VIDEO_PID") cur.videoPid = v.split(' ').value(0).toUInt();
                    else if (k == "AUDIO_PID") cur.audioPid = v.split(' ').value(0).toUInt();
                    else if (k == "STREAM_ID") cur.plpId = v.toUInt();
                    else if (k == "FREQUENCY") cur.frequency = v.toUInt();
                    else if ((k == "SCRAMBLED" && v == "1") || k == "CA_ID") cur.isScrambled = true;
                }
            }
        }
        commitChannel();
    }

    if (!anyLock) emit muxLocked(freqMhz, 0.0f, 0, 0);
                               }
