#pragma once
#include <QDialog>
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QListWidget>
#include <QProgressBar>
#include <QSpinBox>
#include <QProcess>
#include <QHBoxLayout>
#include <QList>
#include <atomic>
#include "RdsDecoder.h"

struct FmStation {
    QString name;
    double freqMhz = 87.5;
    double signalDb = 0.0;
};

class FmDialWidget : public QWidget {
    Q_OBJECT
public:
    explicit FmDialWidget(QWidget *parent = nullptr);
    void setFrequency(double mhz);
    double frequency() const { return m_freq; }

signals:
    void frequencyDragged(double mhz);
    void frequencyReleased(double mhz);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;

private:
    double posToFreq(int x) const;
    double m_freq = 96.90;
    bool m_dragging = false;
};

class FmWindow : public QDialog {
    Q_OBJECT
public:
    explicit FmWindow(QWidget *parent = nullptr);
    ~FmWindow() override;

public slots:
    void stopFm();

protected:
    void closeEvent(QCloseEvent *e) override;

private slots:
    void onStepDown();
    void onStepUp();
    void onPlayCurrent();
    void onStartFmScan();
    void onStartRdsDeepScan();
    void onStopFmScan();
    void onStationDoubleClicked(QListWidgetItem *item);
    void onClearStations();
    void onRdsUpdated(const RdsData &d);
    void onRtlOutputReady();

private:
    void tuneToFrequency(double freqMhz, bool muteAudio = false);
    void scanNextRdsCandidate();
    void updateDisplay();
    void updateRfControlsState();
    int effectiveGainDb() const;
    void saveStations();
    void loadStations();
    void refreshStationList();
    QString stationsJsonPath() const;

    double m_currentFreqMhz = 96.9;
    QList<FmStation> m_stations;
    std::atomic<bool> m_abortScan{false};
    bool m_isDeepScanning = false;
    QList<int> m_deepScanQueue;
    int m_deepScanPos = 0;

    double m_audioAcc = 0.0;
    int m_audioDecimCount = 0;
    double m_deempState = 0.0;

    FmDialWidget *m_dialWidget = nullptr;
    QLabel *m_freqLabel = nullptr;
    QLabel *m_stationHeroLabel = nullptr;
    QLabel *m_rdsRtHeroLabel = nullptr;
    QLabel *m_rdsMetaHeroLabel = nullptr;
    QLabel *m_gainValLabel = nullptr;
    QLabel *m_volValLabel = nullptr;
    QProgressBar *m_signalBar = nullptr;

    QPushButton *m_agcBtn = nullptr;
    QPushButton *m_ampBtn = nullptr;
    QSlider *m_gainSlider = nullptr;
    QSlider *m_volSlider = nullptr;
    QSpinBox *m_minSnrSpin = nullptr;
    QSpinBox *m_ppmSpin = nullptr;

    QProgressBar *m_scanProgress = nullptr;
    QLabel *m_scanStatusLabel = nullptr;
    QWidget *m_presetStrip = nullptr;
    QHBoxLayout *m_presetLayout = nullptr;
    QListWidget *m_stationList = nullptr;

    QPushButton *m_playBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_scanBtn = nullptr;
    QPushButton *m_rdsScanBtn = nullptr;
    QPushButton *m_stopScanBtn = nullptr;

    QProcess *m_rtlProc = nullptr;
    QProcess *m_audioOutProc = nullptr;
    RdsDecoder *m_rdsDecoder = nullptr;
};
