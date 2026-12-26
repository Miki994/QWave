#include "EpgDialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDateTime>
#include <QTimeZone>
#include <QMap>
#include <QCoreApplication>
#include <algorithm>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <linux/dvb/dmx.h>

static int bcd2int(uint8_t b) { return ((b >> 4) * 10) + (b & 0x0F); }

static QDateTime parseMjdBcd(const uint8_t *p) {
    uint32_t mjd = (p[0] << 8) | p[1];
    int y = int((mjd - 15078.2) / 365.25);
    int m = int((mjd - 14956.1 - int(y * 365.25)) / 30.6001);
    int d = mjd - 14956 - int(y * 365.25) - int(m * 30.6001);
    int k = (m == 14 || m == 15) ? 1 : 0;
    y += 1900 + k; m = m - 1 - k * 12;
    return QDateTime(QDate(y, m, d), QTime(bcd2int(p[2]), bcd2int(p[3]), bcd2int(p[4])), QTimeZone::UTC).toLocalTime();
}

static QString decodeDvbStr(const uint8_t *buf, int len) {
    if (len <= 0) return {};
    int off = (buf[0] < 0x20) ? ((buf[0] == 0x10 && len >= 3) ? 3 : 1) : 0;
    return (off < len) ? QString::fromUtf8(reinterpret_cast<const char *>(buf + off), len - off).trimmed() : QString{};
}

EpgDialog::EpgDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("QWave - EPG Programski vodič");
    resize(620, 440);

    auto *lay = new QVBoxLayout(this);
    m_headerLabel = new QLabel("EPG Programski vodič");
    m_headerLabel->setStyleSheet("font-size: 15px; font-weight: bold; color: #3498db;");
    lay->addWidget(m_headerLabel);

    m_epgList = new QListWidget();
    m_epgList->setWordWrap(true);
    lay->addWidget(m_epgList, 1);

    auto *row = new QHBoxLayout();
    m_refreshBtn = new QPushButton("Osveži EPG");
    auto *closeBtn = new QPushButton("Zatvori");
    row->addWidget(m_refreshBtn); row->addStretch(); row->addWidget(closeBtn);
    lay->addLayout(row);

    connect(m_refreshBtn, &QPushButton::clicked, this, &EpgDialog::onRefreshClicked);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::close);
}

void EpgDialog::setCurrentChannel(const ChannelInfo &ch, const QString &streamTitle) {
    m_channel = ch; m_streamTitle = streamTitle;
    m_headerLabel->setText(ch.name.isEmpty() ? "Prvo pokrenite kanal." : "EPG: " + ch.name);
    if (!ch.name.isEmpty()) onRefreshClicked();
}

void EpgDialog::onRefreshClicked() {
    m_epgList->clear();
    if (m_channel.name.isEmpty()) return;

    int fd = ::open("/dev/dvb/adapter0/demux0", O_RDONLY | O_NONBLOCK);
    if (fd < 0) { m_epgList->addItem("Demux0 nije dostupan."); return; }

    struct dmx_sct_filter_params sct{};
    sct.pid = 0x0012;
    sct.filter.filter[0] = 0x40;
    sct.filter.mask[0] = 0xE0;
    sct.timeout = 1000;
    sct.flags = DMX_IMMEDIATE_START;

    if (::ioctl(fd, DMX_SET_FILTER, &sct) < 0) { ::close(fd); m_epgList->addItem("Greška EIT filtera."); return; }

    struct Item { uint16_t sid; QDateTime start; int min; QString title; QString desc; };
    QMap<uint32_t, Item> map;
    uint8_t sec[4096];
    struct pollfd pfd{fd, POLLIN, 0};
    qint64 endMs = QDateTime::currentMSecsSinceEpoch() + 750;

    while (QDateTime::currentMSecsSinceEpoch() < endMs) {
        QCoreApplication::processEvents();
        if (::poll(&pfd, 1, 50) <= 0) continue;
        int len = ::read(fd, sec, sizeof(sec));
        if (len < 18) continue;

        uint16_t sid = (sec[3] << 8) | sec[4];
        for (int p = 14, end = len - 4; p + 12 <= end; ) {
            uint16_t evId = (sec[p] << 8) | sec[p + 1];
            QDateTime st = parseMjdBcd(&sec[p + 2]);
            int dur = bcd2int(sec[p + 7]) * 60 + bcd2int(sec[p + 8]);
            int dLen = ((sec[p + 10] & 0x0F) << 8) | sec[p + 11];
            p += 12;
            if (p + dLen > end) break;

            QString title, desc;
            for (int dp = p, de = p + dLen; dp + 2 <= de; ) {
                uint8_t tag = sec[dp], l = sec[dp + 1];
                dp += 2;
                if (dp + l > de) break;
                if (tag == 0x4D && l >= 5) {
                    int nl = sec[dp + 3];
                    if (4 + nl <= l) {
                        title = decodeDvbStr(&sec[dp + 4], nl);
                        int tp = 4 + nl;
                        if (tp < l && tp + 1 + sec[dp + tp] <= l) desc = decodeDvbStr(&sec[dp + tp + 1], sec[dp + tp]);
                    }
                }
                dp += l;
            }
            uint32_t key = (uint32_t(sid) << 16) | evId;
            if (!title.isEmpty() && !map.contains(key)) map.insert(key, {sid, st, dur, title, desc});
            p += dLen;
        }
    }
    ::close(fd);

    QList<Item> list;
    for (const auto &it : map) if (m_channel.serviceId == 0 || it.sid == m_channel.serviceId) list.append(it);
    if (list.isEmpty()) list = map.values();

    if (list.isEmpty()) { m_epgList->addItem("Ovaj kanal/MUX trenutno ne emituje EPG."); return; }

    std::sort(list.begin(), list.end(), [](const Item &a, const Item &b) { return a.start < b.start; });
    for (const auto &it : list) {
        QString txt = QString("🕒 %1 (%2 min) — %3").arg(it.start.toString("dd.MM HH:mm")).arg(it.min).arg(it.title);
        if (!it.desc.isEmpty()) txt += "\n      " + it.desc;
        m_epgList->addItem(txt);
    }
}
