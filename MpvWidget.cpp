#include "MpvWidget.h"
#include "Lang.h"
#include <QPainter>
#include <QFont>
#include <QMetaObject>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QRegularExpression>
#include <QTimer>
#include <clocale>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/dvb/dmx.h>
#include <libdvbv5/dvb-fe.h>
#include <libdvbv5/dvb-file.h>
#include <libdvbv5/dvb-demux.h>

static struct dvb_v5_fe_parms *s_fe = nullptr;
static struct dvb_file *s_dvbFile = nullptr;
static QString s_loadedConfPath;
static int s_openAdapter = -1;
static int s_openFrontend = -1;
static uint32_t s_tunedFreq = 0;
static uint32_t s_tunedStreamId = 0;
static int s_dmxPat = -1;
static int s_dmxVid = -1;
static int s_dmxAud = -1;
static bool s_lockScheduled = false;
static qint64 s_retuneTimestampMs = 0;

static void closeFilter(int &fd) {
    if (fd >= 0) {
        if (::fcntl(fd, F_GETFD) != -1) dvb_dmx_stop(fd);
        ::close(fd);
        fd = -1;
    }
}

static void closeAllFilters() {
    closeFilter(s_dmxPat);
    closeFilter(s_dmxVid);
    closeFilter(s_dmxAud);
}

static void safeCloseFrontend() {
    closeAllFilters();
    if (s_fe) {
        QByteArray fePath = QString("/dev/dvb/adapter%1/frontend%2").arg(s_openAdapter).arg(s_openFrontend).toUtf8();
        if (::access(fePath.constData(), F_OK) == 0) {
            dvb_fe_close(s_fe);
        }
        s_fe = nullptr;
    }
    s_openAdapter = -1;
    s_openFrontend = -1;
    s_tunedFreq = 0;
    s_tunedStreamId = 0;
}

static void flushDvr(const QByteArray &dvrPath) {
    int fd = ::open(dvrPath.constData(), O_RDONLY | O_NONBLOCK);
    if (fd < 0) return;
    char buf[65536];
    int n = 0;
    while (::read(fd, buf, sizeof(buf)) > 0 && ++n < 80) {}
    ::close(fd);
}

MpvWidget::MpvWidget(QWidget *parent) : QWidget(parent) {
    std::setlocale(LC_NUMERIC, "C");
    setAttribute(Qt::WA_OpaquePaintEvent);

    auto *pollTimer = new QTimer(this);
    connect(pollTimer, &QTimer::timeout, this, [this]() {
        if (!s_fe) return;

        QByteArray fePath = QString("/dev/dvb/adapter%1/frontend%2").arg(s_openAdapter).arg(s_openFrontend).toUtf8();
        if (::access(fePath.constData(), F_OK) != 0) {
            safeCloseFrontend();
            if (m_isPlaying) stopPlayback();
            return;
        }

        if (!m_isPlaying) return;
        if (QDateTime::currentMSecsSinceEpoch() - s_retuneTimestampMs < 400) return;

        if (dvb_fe_get_stats(s_fe) != 0) {
            safeCloseFrontend();
            stopPlayback();
            return;
        }

        uint32_t status = 0;
        dvb_fe_retrieve_stats(s_fe, DTV_STATUS, &status);
        bool locked = (status & FE_HAS_LOCK) != 0;

        int sigPct = 0;
        double snrDb = 0.0;

        if (auto *stSig = dvb_fe_retrieve_stats_layer(s_fe, DTV_STAT_SIGNAL_STRENGTH, 0)) {
            if (stSig->scale == FE_SCALE_RELATIVE) sigPct = qBound(0, int((stSig->uvalue * 100ULL) / 65535ULL), 100);
            else if (stSig->scale == FE_SCALE_DECIBEL) sigPct = qBound(0, int(100 + (stSig->svalue / 1000.0)), 100);
        }
        if (auto *stSnr = dvb_fe_retrieve_stats_layer(s_fe, DTV_STAT_CNR, 0)) {
            if (stSnr->scale == FE_SCALE_DECIBEL) snrDb = stSnr->svalue / 1000.0;
            else if (stSnr->scale == FE_SCALE_RELATIVE) snrDb = (stSnr->uvalue * 35.0) / 65535.0;
        }
        if (locked && sigPct <= 5)
            sigPct = (snrDb > 0.0) ? qBound(20, int(snrDb * 4.5), 100) : 85;

        emit signalStatsUpdated(locked ? sigPct : 0, locked ? snrDb : 0.0, locked);
        if (locked && !m_streamLoaded && !m_isScrambled && !s_lockScheduled) {
            s_lockScheduled = true;
            uint64_t sess = m_playSessionId;
            QTimer::singleShot(450, this, [this, sess]() {
                if (sess == m_playSessionId && m_isPlaying && !m_streamLoaded) {
                    flushDvr(m_dvrPath);
                    triggerMpvLoad(sess);
                }
            });
        }
    });
    pollTimer->start(150);

    m_mpv = mpv_create();
    if (!m_mpv) return;

    mpv_set_option_string(m_mpv, "terminal", "no");
    mpv_set_option_string(m_mpv, "msg-level", "all=no");
    mpv_set_option_string(m_mpv, "vo", "libmpv");
    mpv_set_option_string(m_mpv, "hwdec", "no");
    mpv_set_option_string(m_mpv, "deinterlace", "auto");
    mpv_set_option_string(m_mpv, "vd-lavc-threads", "4");
    mpv_set_option_string(m_mpv, "framedrop", "vo");
    mpv_set_option_string(m_mpv, "video-sync", "desync");
    mpv_set_option_string(m_mpv, "demuxer-lavf-format", "mpegts");
    mpv_set_option_string(m_mpv, "demuxer-lavf-o", "fflags=+discardcorrupt+genpts");
    mpv_set_option_string(m_mpv, "demuxer-lavf-buffersize", "1048576");
    mpv_set_option_string(m_mpv, "cache", "yes");
    mpv_set_option_string(m_mpv, "demuxer-max-bytes", "6MiB");
    mpv_set_option_string(m_mpv, "demuxer-max-back-bytes", "1MiB");
    mpv_set_option_string(m_mpv, "demuxer-readahead-secs", "1.8");
    mpv_set_option_string(m_mpv, "vd-lavc-err-detect", "ignore_err");
    mpv_set_option_string(m_mpv, "hwdec", "no");
    mpv_set_option_string(m_mpv, "vd-lavc-fast", "yes");
    mpv_set_option_string(m_mpv, "sws-fast", "yes");
    mpv_initialize(m_mpv);

    mpv_render_param params[]{
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_SW)},
        {MPV_RENDER_PARAM_INVALID, nullptr}
    };
    if (mpv_render_context_create(&m_mpvRender, m_mpv, params) >= 0)
        mpv_render_context_set_update_callback(m_mpvRender, &MpvWidget::onUpdate, this);

    mpv_observe_property(m_mpv, 0, "media-title", MPV_FORMAT_STRING);
    mpv_set_wakeup_callback(m_mpv, [](void *ctx) {
        QMetaObject::invokeMethod(static_cast<MpvWidget *>(ctx), "onMpvEvents", Qt::QueuedConnection);
    }, this);
}
MpvWidget::~MpvWidget() {
    stopPlayback();
    safeCloseFrontend();
    if (s_dvbFile) { dvb_file_free(s_dvbFile); s_dvbFile = nullptr; }
    if (m_mpvRender) mpv_render_context_free(m_mpvRender);
    if (m_mpv) mpv_terminate_destroy(m_mpv);
}

void MpvWidget::onUpdate(void *ctx) {
    QMetaObject::invokeMethod(static_cast<MpvWidget *>(ctx), "renderFrame", Qt::QueuedConnection);
}

void MpvWidget::renderFrame() {
    if (!m_mpvRender || isHidden() || m_isRadio || width() <= 0 || height() <= 0) return;
    if (m_frameImage.size() != size()) m_frameImage = QImage(size(), QImage::Format_RGB32);

    int sz[2] = {width(), height()};
    size_t stride = m_frameImage.bytesPerLine();
    mpv_render_param params[]{
        {MPV_RENDER_PARAM_SW_SIZE, sz},
        {MPV_RENDER_PARAM_SW_FORMAT, const_cast<char *>("bgr0")},
        {MPV_RENDER_PARAM_SW_STRIDE, &stride},
        {MPV_RENDER_PARAM_SW_POINTER, m_frameImage.bits()},
        {MPV_RENDER_PARAM_INVALID, nullptr}
    };
    if (mpv_render_context_render(m_mpvRender, params) >= 0) update();
}

void MpvWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    if (!m_frameImage.isNull() && m_isPlaying && !m_isScrambled && !m_isRadio) {
        p.drawImage(0, 0, m_frameImage);
        return;
    }
    p.fillRect(rect(), Qt::black);
    if (!m_isPlaying) return;

    QFont f = p.font();
    f.setPointSize(24);
    f.setBold(true);
    p.setFont(f);
    if (m_isScrambled) {
        p.setPen(QColor("#e74c3c"));
        p.drawText(rect(), Qt::AlignCenter, "SCRAMBLED");
    } else if (m_isRadio) {
        p.setPen(QColor("#e67e22"));
        p.drawText(rect(), Qt::AlignCenter, QWaveLang::tr("📻  DIGITALNI UHF RADIO\n\n", "📻  DIGITAL UHF RADIO\n\n") + m_currentDisplayName);
    }
}

void MpvWidget::triggerMpvLoad(uint64_t session) {
    if (session != m_playSessionId || !m_isPlaying || !m_mpv || m_isScrambled || m_streamLoaded) return;
    m_streamLoaded = true;
    const char *cmd[] = {"loadfile", m_dvrPath.constData(), "replace", nullptr};
    mpv_command(m_mpv, cmd);
}

void MpvWidget::onMpvEvents() {
    while (m_mpv) {
        mpv_event *ev = mpv_wait_event(m_mpv, 0);
        if (!ev || ev->event_id == MPV_EVENT_NONE) break;
        if (ev->event_id == MPV_EVENT_START_FILE) {
            m_isPlaying = true;
            emit playbackStateChanged(true);
        } else if (ev->event_id == MPV_EVENT_END_FILE) {
            if (m_isRecording) { QString d; toggleRecording("", d); }
            if (m_isPlaying && !m_isScrambled && m_streamLoaded && m_retryCount < 12) {
                m_retryCount++;
                m_streamLoaded = false;
                uint64_t s = m_playSessionId;
                QTimer::singleShot(250, this, [this, s]() { flushDvr(m_dvrPath); triggerMpvLoad(s); });
            } else {
                emit playbackStateChanged(false);
            }
        } else if (ev->event_id == MPV_EVENT_PROPERTY_CHANGE) {
            auto *prop = static_cast<mpv_event_property *>(ev->data);
            if (prop && prop->format == MPV_FORMAT_STRING && qstrcmp(prop->name, "media-title") == 0)
                if (char *val = *static_cast<char **>(prop->data)) emit mediaTitleChanged(QString::fromUtf8(val));
        }
    }
}

void MpvWidget::playDvbChannel(const QString &channelName, const QString &channelsConfPath,
                               int adapter, int frontend, uint32_t, bool isRadio, bool isScrambled) {
    if (!m_mpv || (m_isPlaying && m_currentDisplayName == channelName)) return;

    QByteArray fePath = QString("/dev/dvb/adapter%1/frontend%2").arg(adapter).arg(frontend).toUtf8();
    if (::access(fePath.constData(), F_OK) != 0) {
        safeCloseFrontend();
        emit signalStatsUpdated(0, 0.0, false);
        return;
    }

    uint64_t session = ++m_playSessionId;
    s_lockScheduled = false;
    m_isScrambled = isScrambled;
    m_isRadio = isRadio;
    m_currentDisplayName = channelName;
    m_dvrPath = QString("/dev/dvb/adapter%1/dvr0").arg(adapter).toUtf8();
    m_streamLoaded = false;
    m_retryCount = 0;
    m_isPlaying = true;
    if (m_isRecording) { QString d; toggleRecording("", d); }

    closeAllFilters();
    flushDvr(m_dvrPath);
    if (isRadio || isScrambled) m_frameImage = QImage();
    update();

    if (isScrambled) {
        const char *stopCmd[] = {"stop", nullptr};
        mpv_command(m_mpv, stopCmd);
        emit signalStatsUpdated(0, 0.0, false);
        return;
    }

    if (!s_dvbFile || s_loadedConfPath != channelsConfPath) {
        if (s_dvbFile) dvb_file_free(s_dvbFile);
        s_dvbFile = dvb_read_file_format(channelsConfPath.toUtf8().constData(), SYS_UNDEFINED, FILE_DVBV5);
        s_loadedConfPath = channelsConfPath;
    }
    if (!s_dvbFile) return;

    struct dvb_entry *entry = nullptr;
    for (struct dvb_entry *e = s_dvbFile->first_entry; e; e = e->next) {
        if (e->channel && QString::fromUtf8(e->channel) == channelName) {
            entry = e;
            break;
        }
    }
    if (!entry) return;

    if (!s_fe || s_openAdapter != adapter || s_openFrontend != frontend) {
        safeCloseFrontend();
        s_fe = dvb_fe_open(adapter, frontend, 0, 0);
        s_openAdapter = adapter;
        s_openFrontend = frontend;
        s_tunedFreq = 0;
    }
    if (!s_fe) return;

    uint32_t freq = 0, sid = 0;
    for (unsigned i = 0; i < entry->n_props; ++i) {
        if (entry->props[i].cmd == DTV_FREQUENCY) freq = entry->props[i].u.data;
        if (entry->props[i].cmd == DTV_STREAM_ID) sid = entry->props[i].u.data;
    }

    bool needRetune = (s_tunedFreq != freq || s_tunedStreamId != sid);
    if (needRetune) {
        const char *stopCmd[] = {"stop", nullptr};
        mpv_command(m_mpv, stopCmd);
        s_tunedFreq = freq;
        s_tunedStreamId = sid;
        s_retuneTimestampMs = QDateTime::currentMSecsSinceEpoch();

        dvb_set_compat_delivery_system(s_fe, SYS_DVBT2);
        for (unsigned i = 0; i < entry->n_props; ++i) {
            if (entry->props[i].cmd == DTV_DELIVERY_SYSTEM) continue;
            dvb_fe_store_parm(s_fe, entry->props[i].cmd, entry->props[i].u.data);
        }
        dvb_fe_set_parms(s_fe);
    }

    mpv_set_property_string(m_mpv, "vid", isRadio ? "no" : "auto");
    mpv_set_property_string(m_mpv, "aid", "auto");
    mpv_set_property_string(m_mpv, "demuxer-lavf-probesize", isRadio ? "32768" : (needRetune ? "2500000" : "1000000"));
    mpv_set_property_string(m_mpv, "demuxer-lavf-analyzeduration", isRadio ? "0.3" : (needRetune ? "2.2" : "0.9"));

    QByteArray dmxPath = QString("/dev/dvb/adapter%1/demux0").arg(adapter).toUtf8();
    auto openPid = [&](uint16_t pid, int &fdOut) {
        int fd = ::open(dmxPath.constData(), O_RDWR | O_NONBLOCK);
        if (fd < 0) return;
        ::ioctl(fd, DMX_SET_BUFFER_SIZE, 4 * 1024 * 1024);
        dvb_set_pesfilter(fd, pid, DMX_PES_OTHER, DMX_OUT_TS_TAP, 4 * 1024 * 1024);
        fdOut = fd;
    };

    openPid(0x0000, s_dmxPat);
    if (!isRadio && entry->video_pid_len > 0) openPid(entry->video_pid[0], s_dmxVid);
    if (entry->audio_pid_len > 0) openPid(entry->audio_pid[0], s_dmxAud);

    if (!needRetune) {
        s_lockScheduled = true;
        QTimer::singleShot(80, this, [this, session]() {
            if (session == m_playSessionId && m_isPlaying && !m_streamLoaded) {
                flushDvr(m_dvrPath);
                triggerMpvLoad(session);
            }
        });
    }
                               }

                               void MpvWidget::stopPlayback() {
                                   m_playSessionId++;
                                   m_streamLoaded = false;
                                   s_lockScheduled = false;
                                   if (!m_mpv) return;
                                   if (m_isRecording) { QString d; toggleRecording("", d); }

                                   const char *cmd[] = {"stop", nullptr};
                                   mpv_command(m_mpv, cmd);
                                   safeCloseFrontend();
                                   if (!m_dvrPath.isEmpty()) flushDvr(m_dvrPath);

                                   m_isPlaying = m_isRadio = m_isScrambled = false;
                                   m_currentDisplayName.clear();
                                   m_frameImage = QImage();
                                   update();
                                   emit signalStatsUpdated(0, 0.0, false);
                                   emit playbackStateChanged(false);
                               }

                               void MpvWidget::setVolume(int vol) {
                                   if (m_mpv) { double v = vol; mpv_set_property(m_mpv, "volume", MPV_FORMAT_DOUBLE, &v); }
                               }

                               bool MpvWidget::toggleRecording(const QString &channelName, QString &outFilePath) {
                                   if (!m_mpv) return false;
                                   if (!m_isRecording) {
                                       QString dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
                                       if (dir.isEmpty()) dir = QDir::homePath() + "/Videos";
                                       QDir().mkpath(dir);
                                       QString safe = channelName; safe.replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");
                                       outFilePath = QString("%1/QWave_%2_%3.ts").arg(dir, safe, QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"));
                                       if (mpv_set_property_string(m_mpv, "stream-record", outFilePath.toUtf8().constData()) >= 0) {
                                           m_isRecording = true; emit recordingStateChanged(true, outFilePath); return true;
                                       }
                                       return false;
                                   }
                                   mpv_set_property_string(m_mpv, "stream-record", "");
                                   m_isRecording = false; emit recordingStateChanged(false, ""); return false;
                               }
