#pragma once
#include <QWidget>
#include <QImage>
#include <QString>
#include <cstdint>
#include <mpv/client.h>
#include <mpv/render.h>

class MpvWidget : public QWidget {
    Q_OBJECT
public:
    explicit MpvWidget(QWidget *parent = nullptr);
    ~MpvWidget() override;

    void playDvbChannel(const QString &channelName, const QString &channelsConfPath,
                        int adapter, int frontend, uint32_t serviceId = 0,
                        bool isRadio = false, bool isScrambled = false);
    void stopPlayback();
    void setVolume(int vol);
    bool toggleRecording(const QString &channelName, QString &outFilePath);
    bool isRecording() const { return m_isRecording; }

signals:
    void playbackStateChanged(bool playing);
    void recordingStateChanged(bool recording, const QString &filePath);
    void mediaTitleChanged(const QString &title);
    void signalStatsUpdated(int signalPercent, double snrDb, bool locked);

protected:
    void paintEvent(QPaintEvent *event) override;

private slots:
    void onMpvEvents();
    void renderFrame();

private:
    void triggerMpvLoad(uint64_t session);
    static void onUpdate(void *ctx);

    mpv_handle *m_mpv = nullptr;
    mpv_render_context *m_mpvRender = nullptr;
    QImage m_frameImage;
    QString m_currentDisplayName;
    QByteArray m_dvrPath;
    uint64_t m_playSessionId = 0;
    int m_retryCount = 0;
    bool m_streamLoaded = false;
    bool m_isRecording = false;
    bool m_isPlaying = false;
    bool m_isRadio = false;
    bool m_isScrambled = false;
};
