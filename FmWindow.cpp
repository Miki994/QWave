#include "FmWindow.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QPainter>
#include <QRadialGradient>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QScrollArea>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCloseEvent>
#include <QTimer>
#include <thread>
#include <mutex>
#include <algorithm>
#include <cmath>

static std::mutex s_rdsMtx;

FmDialWidget::FmDialWidget(QWidget *parent) : QWidget(parent) {
    setMinimumHeight(86);
    setMaximumHeight(96);
    setCursor(Qt::PointingHandCursor);
}

void FmDialWidget::setFrequency(double mhz) {
    m_freq = qBound(87.50, mhz, 108.00);
    update();
}

double FmDialWidget::posToFreq(int x) const {
    const int pad = 24;
    int w = qMax(1, width() - pad * 2);
    double ratio = qBound(0.0, double(x - pad) / double(w), 1.0);
    double raw = 87.5 + ratio * (108.0 - 87.5);
    return qBound(87.50, std::round(raw * 20.0) / 20.0, 108.00);
}

void FmDialWidget::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) {
        m_dragging = true;
        setFrequency(posToFreq(e->pos().x()));
        emit frequencyDragged(m_freq);
    }
}

void FmDialWidget::mouseMoveEvent(QMouseEvent *e) {
    if (m_dragging) {
        setFrequency(posToFreq(e->pos().x()));
        emit frequencyDragged(m_freq);
    }
}

void FmDialWidget::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        setFrequency(posToFreq(e->pos().x()));
        emit frequencyReleased(m_freq);
    }
}

void FmDialWidget::wheelEvent(QWheelEvent *e) {
    double step = (e->angleDelta().y() > 0) ? 0.05 : -0.05;
    setFrequency(m_freq + step);
    emit frequencyReleased(m_freq);
}

void FmDialWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const int pad = 24;
    const int w = width() - pad * 2;
    if (w <= 10) return;

    p.fillRect(rect(), Qt::transparent);

    const double minF = 87.5;
    const double maxF = 108.0;
    const double span = maxF - minF;
    const int tickTop = 14;
    const int tickBottom = 46;

    int totalSteps = qRound(span / 0.2);
    for (int i = 0; i <= totalSteps; ++i) {
        double f = minF + i * 0.2;
        double ratio = (f - minF) / span;
        int x = pad + qRound(ratio * w);

        int tenth = qRound(f * 10.0);
        bool isMajor = (tenth % 20 == 0);
        bool isMid = (tenth % 10 == 0);

        if (isMajor) {
            p.setPen(QPen(QColor("#8e99a4"), 1.6));
            p.drawLine(x, tickTop, x, tickBottom);
            p.setPen(QColor("#8e99a4"));
            QFont fn = p.font();
            fn.setPointSize(9);
            fn.setBold(true);
            p.setFont(fn);
            p.drawText(QRect(x - 20, tickBottom + 6, 40, 20), Qt::AlignCenter, QString::number(qRound(f)));
        } else if (isMid) {
            p.setPen(QPen(QColor("#4e5861"), 1.2));
            p.drawLine(x, tickTop + 6, x, tickBottom - 2);
        } else {
            p.setPen(QPen(QColor("#323940"), 1.0));
            p.drawLine(x, tickTop + 10, x, tickBottom - 4);
        }
    }

    double curRatio = (m_freq - minF) / span;
    int cx = pad + qRound(curRatio * w);

    QRadialGradient glow(cx, (tickTop + tickBottom) / 2.0, 28);
    glow.setColorAt(0.0, QColor(231, 76, 60, 110));
    glow.setColorAt(1.0, QColor(231, 76, 60, 0));
    p.fillRect(QRect(cx - 28, 4, 56, tickBottom), glow);

    p.setPen(QPen(QColor("#ff2e55"), 2.6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(cx, tickTop - 6, cx, tickBottom + 2);

    QRect pillRect(cx - 24, tickBottom + 5, 48, 22);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#ff2e55"));
    p.drawRoundedRect(pillRect, 11, 11);

    p.setPen(Qt::white);
    QFont fp = p.font();
    fp.setPointSize(9);
    fp.setBold(true);
    p.setFont(fp);
    p.drawText(pillRect, Qt::AlignCenter, QString::number(m_freq, 'f', 1));
}
FmWindow::FmWindow(QWidget *parent) : QDialog(parent) {
    setWindowTitle("QWave - FM Radio & RDS (RTL-SDR)");
    resize(780, 650);
    setStyleSheet(
        "QDialog { background-color: #121417; color: #ecf0f1; }"
        "QLabel { color: #dce1e7; }"
        "QPushButton { background-color: #1f242b; color: #ecf0f1; border: 1px solid #303742; border-radius: 6px; padding: 6px 12px; font-weight: bold; }"
        "QPushButton:hover { background-color: #2a313b; border-color: #4a5568; }"
        "QPushButton:disabled { color: #5c6672; background-color: #171a1f; }"
        "QSpinBox { background-color: #1b2026; color: #ecf0f1; border: 1px solid #303742; border-radius: 5px; padding: 4px 6px; }"
        "QListWidget { background-color: #16191e; color: #ecf0f1; border: 1px solid #282e37; border-radius: 8px; padding: 4px; outline: none; }"
        "QListWidget::item { padding: 7px 10px; border-radius: 5px; margin: 1px 0; }"
        "QListWidget::item:selected { background-color: #ff2e55; color: #ffffff; }"
        "QListWidget::item:hover:!selected { background-color: #232830; }"
    );

    m_rdsDecoder = new RdsDecoder(this);
    m_rtlProc = new QProcess(this);
    m_audioOutProc = new QProcess(this);

    auto *mainLay = new QVBoxLayout(this);
    mainLay->setContentsMargins(16, 14, 16, 14);
    mainLay->setSpacing(10);

    auto *heroFrame = new QFrame();
    heroFrame->setStyleSheet(
        "QFrame { border-radius: 12px; border: 1px solid #262b34; "
        "background: qradialgradient(cx:0.5, cy:0.42, radius:0.68, fx:0.5, fy:0.42, stop:0 #2d1b36, stop:0.65 #171a20, stop:1 #13161b); }"
    );
    auto *heroLay = new QVBoxLayout(heroFrame);
    heroLay->setContentsMargins(14, 12, 14, 8);
    heroLay->setSpacing(4);

    auto *topRow = new QHBoxLayout();
    auto *bDn = new QPushButton("«  -0.05");
    auto *bUp = new QPushButton("+0.05  »");
    bDn->setFixedSize(88, 36);
    bUp->setFixedSize(88, 36);

    auto *centerInfo = new QVBoxLayout();
    centerInfo->setSpacing(2);

    m_freqLabel = new QLabel("96.90 MHz");
    m_freqLabel->setAlignment(Qt::AlignCenter);
    m_freqLabel->setStyleSheet("font: bold 42px 'Sans Serif'; color: #ffffff; background: transparent; border: none;");

    auto *subBand = new QLabel("FM  •  WFM STEREO");
    subBand->setAlignment(Qt::AlignCenter);
    subBand->setStyleSheet("font: bold 11px 'Sans Serif'; color: #9aa5b4; letter-spacing: 1px; background: transparent; border: none;");

    m_stationHeroLabel = new QLabel("FM 96.90 MHz");
    m_stationHeroLabel->setAlignment(Qt::AlignCenter);
    m_stationHeroLabel->setStyleSheet("font: bold 16px 'Sans Serif'; color: #ff2e55; background: transparent; border: none;");

    m_rdsRtHeroLabel = new QLabel(""); m_rdsRtHeroLabel->setVisible(false);
    m_rdsRtHeroLabel->setAlignment(Qt::AlignCenter);
    m_rdsRtHeroLabel->setStyleSheet("font: 12px 'Sans Serif'; color: #cfd6df; background: transparent; border: none;");

    m_rdsMetaHeroLabel = new QLabel(""); m_rdsMetaHeroLabel->setVisible(false);
    m_rdsMetaHeroLabel->setAlignment(Qt::AlignCenter);
    m_rdsMetaHeroLabel->setStyleSheet("font: 11px monospace; color: #8e99a4; background: transparent; border: none;");

    centerInfo->addWidget(m_freqLabel);
    centerInfo->addWidget(subBand);
    centerInfo->addWidget(m_stationHeroLabel);
    centerInfo->addWidget(m_rdsRtHeroLabel);
    centerInfo->addWidget(m_rdsMetaHeroLabel);

    topRow->addWidget(bDn);
    topRow->addStretch();
    topRow->addLayout(centerInfo);
    topRow->addStretch();
    topRow->addWidget(bUp);
    heroLay->addLayout(topRow);

    m_dialWidget = new FmDialWidget();
    heroLay->addWidget(m_dialWidget);
    mainLay->addWidget(heroFrame);

    auto *rfCard = new QFrame();
    rfCard->setStyleSheet("QFrame { background-color: #181c22; border: 1px solid #282e37; border-radius: 10px; }");
    auto *rfLay = new QVBoxLayout(rfCard);
    rfLay->setContentsMargins(12, 8, 12, 8);
    rfLay->setSpacing(8);

    auto *rfRow1 = new QHBoxLayout();
    m_agcBtn = new QPushButton("AGC: OFF");
    m_agcBtn->setCheckable(true);
    m_agcBtn->setChecked(false);
    m_agcBtn->setStyleSheet(
        "QPushButton { background-color: #232830; border: 1px solid #3a424e; color: #aeb9c6; border-radius: 6px; padding: 5px 10px; }"
        "QPushButton:checked { background-color: #27ae60; border-color: #2ecc71; color: #ffffff; }"
    );

    m_ampBtn = new QPushButton("AMP +12dB: OFF");
    m_ampBtn->setCheckable(true);
    m_ampBtn->setChecked(false);
    m_ampBtn->setStyleSheet(
        "QPushButton { background-color: #232830; border: 1px solid #3a424e; color: #aeb9c6; border-radius: 6px; padding: 5px 10px; }"
        "QPushButton:checked { background-color: #e67e22; border-color: #f39c12; color: #ffffff; }"
    );

    m_gainSlider = new QSlider(Qt::Horizontal);
    m_gainSlider->setRange(0, 38);
    m_gainSlider->setValue(18);
    m_gainValLabel = new QLabel("18 dB");
    m_gainValLabel->setMinimumWidth(52);
    m_gainValLabel->setStyleSheet("font: bold 12px monospace; color: #2ecc71; border: none; background: transparent;");

    m_ppmSpin = new QSpinBox();
    m_ppmSpin->setRange(-80, 80);
    m_ppmSpin->setValue(0);
    m_ppmSpin->setSuffix(" ppm");

    m_volSlider = new QSlider(Qt::Horizontal);
    m_volSlider->setRange(0, 100);
    m_volSlider->setValue(85);
    m_volSlider->setFixedWidth(75);
    m_volValLabel = new QLabel("85%");
    m_volValLabel->setMinimumWidth(34);
    m_volValLabel->setStyleSheet("font: bold 11px monospace; border: none; background: transparent;");

    m_playBtn = new QPushButton("▶ Play");
    m_playBtn->setStyleSheet("QPushButton { background-color: #27ae60; color: white; border: none; border-radius: 6px; padding: 6px 12px; font-weight: bold; } QPushButton:hover { background-color: #2ecc71; }");
    m_stopBtn = new QPushButton("■ Stop");
    m_stopBtn->setStyleSheet("QPushButton { background-color: #c0392b; color: white; border: none; border-radius: 6px; padding: 6px 12px; font-weight: bold; } QPushButton:hover { background-color: #e74c3c; }");

    rfRow1->addWidget(m_agcBtn);
    rfRow1->addWidget(m_ampBtn);
    rfRow1->addWidget(new QLabel("Gain:"));
    rfRow1->addWidget(m_gainSlider, 1);
    rfRow1->addWidget(m_gainValLabel);
    rfRow1->addWidget(new QLabel("Centar:"));
    rfRow1->addWidget(m_ppmSpin);
    rfRow1->addWidget(new QLabel("Vol:"));
    rfRow1->addWidget(m_volSlider);
    rfRow1->addWidget(m_volValLabel);
    rfRow1->addWidget(m_playBtn);
    rfRow1->addWidget(m_stopBtn);
    rfLay->addLayout(rfRow1);

    m_signalBar = new QProgressBar();
    m_signalBar->setRange(0, 100);
    m_signalBar->setFixedHeight(18);
    m_signalBar->setFormat("RF Signal %p%");
    m_signalBar->setStyleSheet(
        "QProgressBar { border: 1px solid #2e3540; border-radius: 5px; background: #121417; color: #fff; text-align: center; font-size: 11px; font-weight: bold; } "
        "QProgressBar::chunk { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #27ae60, stop:1 #2ecc71); border-radius: 4px; }"
    );
    rfLay->addWidget(m_signalBar);
    mainLay->addWidget(rfCard);
    auto *favHeader = new QHBoxLayout();
    auto *favLbl = new QLabel("♥  Memorisane FM stanice");
    favLbl->setStyleSheet("font: bold 12px 'Sans Serif'; color: #ff2e55;");

    m_minSnrSpin = new QSpinBox();
    m_minSnrSpin->setRange(3, 35);
    m_minSnrSpin->setValue(8);
    m_minSnrSpin->setPrefix("Min: ");
    m_minSnrSpin->setSuffix(" dB");

    m_scanBtn = new QPushButton("⚡ Brzi Scan");
    m_scanBtn->setToolTip("Brzo skeniranje frekvencija preko rtl_power (bez čekanja RDS-a)");

    m_rdsScanBtn = new QPushButton("📡 RDS Deep Scan");
    m_rdsScanBtn->setToolTip("Sporije skeniranje koje na svakoj stanici čita RDS PS naziv i sortirano upisuje u listu");
    m_rdsScanBtn->setStyleSheet("QPushButton { background-color: #2980b9; color: white; border: none; border-radius: 6px; padding: 6px 12px; } QPushButton:hover { background-color: #3498db; }");

    m_stopScanBtn = new QPushButton("Stop Scan");
    m_stopScanBtn->setEnabled(false);
    auto *bClr = new QPushButton("Obriši");

    favHeader->addWidget(favLbl);
    favHeader->addStretch();
    favHeader->addWidget(m_minSnrSpin);
    favHeader->addWidget(m_scanBtn);
    favHeader->addWidget(m_rdsScanBtn);
    favHeader->addWidget(m_stopScanBtn);
    favHeader->addWidget(bClr);
    mainLay->addLayout(favHeader);

    auto *scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFixedHeight(46);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setStyleSheet("QScrollArea { border: none; background: transparent; }");

    m_presetStrip = new QWidget();
    m_presetStrip->setStyleSheet("background: transparent;");
    m_presetLayout = new QHBoxLayout(m_presetStrip);
    m_presetLayout->setContentsMargins(0, 2, 0, 2);
    m_presetLayout->setSpacing(6);
    scrollArea->setWidget(m_presetStrip);
    mainLay->addWidget(scrollArea);

    m_stationList = new QListWidget();
    mainLay->addWidget(m_stationList, 1);

    auto *footRow = new QHBoxLayout();
    m_scanStatusLabel = new QLabel("Savet: Pokrenite 'RDS Deep Scan' za automatsko očitavanje imena svih FM stanica.");
    m_scanStatusLabel->setStyleSheet("font-size: 11px; color: #8e99a4;");
    m_scanProgress = new QProgressBar();
    m_scanProgress->setFixedWidth(160);
    m_scanProgress->setFixedHeight(14);
    m_scanProgress->setTextVisible(false);
    m_scanProgress->setStyleSheet("QProgressBar { border: 1px solid #2e3540; border-radius: 4px; background: #16191e; } QProgressBar::chunk { background: #ff2e55; }");
    footRow->addWidget(m_scanStatusLabel, 1);
    footRow->addWidget(m_scanProgress);
    mainLay->addLayout(footRow);

    connect(bDn, &QPushButton::clicked, this, &FmWindow::onStepDown);
    connect(bUp, &QPushButton::clicked, this, &FmWindow::onStepUp);
    connect(m_playBtn, &QPushButton::clicked, this, &FmWindow::onPlayCurrent);
    connect(m_stopBtn, &QPushButton::clicked, this, &FmWindow::stopFm);
    connect(m_scanBtn, &QPushButton::clicked, this, &FmWindow::onStartFmScan);
    connect(m_rdsScanBtn, &QPushButton::clicked, this, &FmWindow::onStartRdsDeepScan);
    connect(m_stopScanBtn, &QPushButton::clicked, this, &FmWindow::onStopFmScan);
    connect(bClr, &QPushButton::clicked, this, &FmWindow::onClearStations);

    connect(m_dialWidget, &FmDialWidget::frequencyDragged, this, [this](double mhz) {
        m_currentFreqMhz = mhz;
        updateDisplay();
    });
    connect(m_dialWidget, &FmDialWidget::frequencyReleased, this, [this](double mhz) {
        tuneToFrequency(mhz, false);
    });

    connect(m_agcBtn, &QPushButton::toggled, this, [this](bool) {
        updateRfControlsState();
        if (m_rtlProc->state() != QProcess::NotRunning) onPlayCurrent();
    });
        connect(m_ampBtn, &QPushButton::toggled, this, [this](bool) {
            updateRfControlsState();
            if (m_rtlProc->state() != QProcess::NotRunning) onPlayCurrent();
        });
            connect(m_gainSlider, &QSlider::valueChanged, this, [this](int) { updateRfControlsState(); });
            connect(m_gainSlider, &QSlider::sliderReleased, this, [this]() {
                if (m_rtlProc->state() != QProcess::NotRunning) onPlayCurrent();
            });
                connect(m_volSlider, &QSlider::valueChanged, this, [this](int v) { m_volValLabel->setText(QString("%1%").arg(v)); });
                connect(m_volSlider, &QSlider::sliderReleased, this, [this]() {
                    if (m_rtlProc->state() != QProcess::NotRunning) onPlayCurrent();
                });
                    connect(m_ppmSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
                        if (m_rtlProc->state() != QProcess::NotRunning) onPlayCurrent();
                    });
                        connect(m_minSnrSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, &FmWindow::refreshStationList);
                        connect(m_stationList, &QListWidget::itemDoubleClicked, this, &FmWindow::onStationDoubleClicked);
                        connect(m_rdsDecoder, &RdsDecoder::rdsUpdated, this, &FmWindow::onRdsUpdated);
                        connect(m_rtlProc, &QProcess::readyReadStandardOutput, this, &FmWindow::onRtlOutputReady);

                        updateRfControlsState();
                        updateDisplay();
                        loadStations();
}

FmWindow::~FmWindow() { stopFm(); }
void FmWindow::closeEvent(QCloseEvent *e) { stopFm(); QDialog::closeEvent(e); }
QString FmWindow::stationsJsonPath() const { QString d = QDir::homePath() + "/.config/QWave"; QDir().mkpath(d); return d + "/fm_stations.json"; }

int FmWindow::effectiveGainDb() const {
    if (m_agcBtn->isChecked()) return 0;
    int base = m_gainSlider->value();
    if (m_ampBtn->isChecked()) base += 12;
    return qBound(1, base, 49);
}

void FmWindow::updateRfControlsState() {
    bool agc = m_agcBtn->isChecked();
    m_agcBtn->setText(agc ? "AGC: ON" : "AGC: OFF");
    m_ampBtn->setEnabled(!agc);
    m_gainSlider->setEnabled(!agc);
    m_ampBtn->setText(m_ampBtn->isChecked() ? "AMP +12dB: ON" : "AMP +12dB: OFF");
    m_gainValLabel->setText(agc ? "AUTO" : QString("%1 dB").arg(effectiveGainDb()));
}

void FmWindow::onRtlOutputReady() {}

void FmWindow::loadStations() {
    m_stations.clear();
    QFile f(stationsJsonPath());
    if (f.open(QIODevice::ReadOnly)) {
        for (const auto &v : QJsonDocument::fromJson(f.readAll()).object().value("stations").toArray()) {
            auto o = v.toObject();
            m_stations.append({o.value("name").toString(), o.value("freq").toDouble(87.5), o.value("snr").toDouble(15.0)});
        }
    }
    std::sort(m_stations.begin(), m_stations.end(), [](const FmStation &a, const FmStation &b) {
        return a.freqMhz < b.freqMhz;
    });
    refreshStationList();
}

void FmWindow::saveStations() {
    std::sort(m_stations.begin(), m_stations.end(), [](const FmStation &a, const FmStation &b) {
        return a.freqMhz < b.freqMhz;
    });
    QJsonArray a;
    for (const auto &s : m_stations) a.append(QJsonObject{{"name", s.name}, {"freq", s.freqMhz}, {"snr", s.signalDb}});
    QFile f(stationsJsonPath());
    if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(QJsonObject{{"stations", a}}).toJson());
}

void FmWindow::refreshStationList() {
    m_stationList->clear();
    while (QLayoutItem *item = m_presetLayout->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }

    double minSnr = m_minSnrSpin->value();
    for (int i = 0; i < m_stations.size(); ++i) {
        const auto &s = m_stations.value(i);
        if (s.signalDb < minSnr) continue;
        int pct = qBound(15, qRound(s.signalDb * 3.5), 100);
        auto *it = new QListWidgetItem(QString("%1 MHz   •   %2   [Signal %3%]").arg(s.freqMhz, 6, 'f', 2).arg(s.name, -18).arg(pct));
        it->setData(Qt::UserRole, i);
        m_stationList->addItem(it);

        bool isCurrent = std::abs(s.freqMhz - m_currentFreqMhz) < 0.04;
        auto *pill = new QPushButton(QString("%1").arg(s.freqMhz, 0, 'f', 1));
        pill->setFixedHeight(30);
        pill->setToolTip(QString("%1 (%2 MHz)").arg(s.name).arg(s.freqMhz, 0, 'f', 2));
        pill->setStyleSheet(isCurrent
            ? "QPushButton { background-color: #ff2e55; color: #ffffff; border: none; border-radius: 7px; padding: 0 12px; font-weight: bold; }"
            : "QPushButton { background-color: #1d222a; color: #cfd6df; border: 1px solid #2e3642; border-radius: 7px; padding: 0 12px; } QPushButton:hover { background-color: #2a313c; }");
        double targetFreq = s.freqMhz;
        connect(pill, &QPushButton::clicked, this, [this, targetFreq]() { tuneToFrequency(targetFreq, false); });
        m_presetLayout->addWidget(pill);
    }
    m_presetLayout->addStretch();
}

void FmWindow::updateDisplay() {
    m_freqLabel->setText(QString("%1 MHz").arg(m_currentFreqMhz, 0, 'f', 2));
    m_dialWidget->setFrequency(m_currentFreqMhz);

    QString foundName = QString("FM %1 MHz").arg(m_currentFreqMhz, 0, 'f', 2);
    for (const auto &s : m_stations) {
        if (std::abs(s.freqMhz - m_currentFreqMhz) < 0.04) {
            foundName = s.name;
            break;
        }
    }
    m_stationHeroLabel->setText(foundName);
}

void FmWindow::onStepDown() { tuneToFrequency(qMax(87.50, m_currentFreqMhz - 0.05), false); }
void FmWindow::onStepUp() { tuneToFrequency(qMin(108.00, m_currentFreqMhz + 0.05), false); }
void FmWindow::onPlayCurrent() { tuneToFrequency(m_currentFreqMhz, false); }

void FmWindow::stopFm() {
    if (m_rtlProc->state() != QProcess::NotRunning) {
        m_rtlProc->kill();
        m_rtlProc->waitForFinished(350);
    }
    if (m_audioOutProc->state() != QProcess::NotRunning) {
        m_audioOutProc->kill();
        m_audioOutProc->waitForFinished(350);
    }
    QProcess::execute("pkill", {"-9", "-x", "rtl_fm"});
    QProcess::execute("pkill", {"-9", "-x", "rtl_sdr"});
    m_signalBar->setValue(0);
}

void FmWindow::tuneToFrequency(double freqMhz, bool muteAudio) {
    stopFm();
    m_currentFreqMhz = qBound(87.50, freqMhz, 108.00);
    updateDisplay();
    refreshStationList();

    m_rdsDecoder->reset();
    m_rdsRtHeroLabel->clear();
    m_rdsRtHeroLabel->setVisible(false);
    m_rdsMetaHeroLabel->clear();
    m_rdsMetaHeroLabel->setVisible(false);

    int sigPct = 72;
    for (const auto &s : m_stations) {
        if (std::abs(s.freqMhz - m_currentFreqMhz) < 0.08) {
            sigPct = qBound(25, qRound(s.signalDb * 3.5), 100);
            break;
        }
    }
    m_signalBar->setValue(sigPct);

    int effGain = effectiveGainDb();
    QString gainArg = (effGain > 0) ? QString("-g %1").arg(effGain) : "-g 0";

    if (!muteAudio) {
        QString cmd = QString("rtl_fm -f %1M -M fm -s 200k -r 48k %2 -p %3 -F 9 -A fast -E deemp 2>/dev/null | "
                              "mpv --no-video --no-terminal --volume=%4 --demuxer=rawaudio --demuxer-rawaudio-format=s16le --demuxer-rawaudio-rate=48000 --demuxer-rawaudio-channels=1 - >/dev/null 2>&1")
                          .arg(m_currentFreqMhz, 0, 'f', 2).arg(gainArg).arg(m_ppmSpin->value()).arg(m_volSlider->value());
        m_rtlProc->start("bash", {"-c", cmd});
    }

    QString rfMode = m_agcBtn->isChecked() ? "AGC Auto" : QString("%1 dB%2").arg(effGain).arg(m_ampBtn->isChecked() ? " (AMP)" : "");
    m_scanStatusLabel->setText(QString("Aktivno: %1 MHz  •  WFM 48k Stereo/De-emp  •  RF: %2  •  Centar: %3 ppm").arg(m_currentFreqMhz, 0, 'f', 2).arg(rfMode).arg(m_ppmSpin->value()));
}

void FmWindow::onRdsUpdated(const RdsData &d) {
    if (!d.psName.isEmpty()) {
        m_stationHeroLabel->setText(d.psName);
        bool updatedList = false;
        for (auto &s : m_stations) {
            if (std::abs(s.freqMhz - m_currentFreqMhz) < 0.04) {
                if (s.name != d.psName) {
                    s.name = d.psName;
                    updatedList = true;
                }
                break;
            }
        }
        if (updatedList) {
            saveStations();
            refreshStationList();
        }
    }
    if (!d.radioText.isEmpty()) { m_rdsRtHeroLabel->setText(d.radioText); m_rdsRtHeroLabel->setVisible(true); }
    if (!d.piCode.isEmpty() || !d.psName.isEmpty()) { m_rdsMetaHeroLabel->setText(QString("PI: %1   •   PTY: %2").arg(d.piCode.isEmpty() ? "----" : d.piCode, d.programType.isEmpty() ? "None" : d.programType)); m_rdsMetaHeroLabel->setVisible(true); }
}
void FmWindow::onStartFmScan() {
    stopFm();
    m_isDeepScanning = false;
    m_abortScan = false;
    m_scanBtn->setEnabled(false);
    m_rdsScanBtn->setEnabled(false);
    m_stopScanBtn->setEnabled(true);
    m_scanProgress->setValue(15);
    m_scanStatusLabel->setText("Brzi FM Scan (87.5 – 108.0 MHz)...");
    QFile::remove("/tmp/qwave_fm.csv");

    auto *p = new QProcess(this);
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p](int, QProcess::ExitStatus) {
        p->deleteLater();
        QFile f("/tmp/qwave_fm.csv");
        if (!m_abortScan && f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QMap<int, double> pk;
            while (!f.atEnd()) {
                QStringList c = QString::fromUtf8(f.readLine()).split(',');
                double f0 = c.value(2).toDouble(), st = c.value(4).toDouble();
                for (int i = 6; i < c.size(); ++i) {
                    int k = qRound(((f0 + (i - 6) * st) / 1e6) * 100.0);
                    double db = c.value(i).toDouble();
                    if (k >= 8750 && k <= 10800 && db > pk.value(k, -999.0)) pk.insert(k, db);
                }
            }
            QList<double> v = pk.values();
            std::sort(v.begin(), v.end());
            double noise = v.isEmpty() ? -30.0 : v.value(v.size() / 2);
            double minSnr = m_minSnrSpin->value();

            for (int k = 8750; k <= 10800; k += 10) {
                double val = -999.0;
                for (int d = -4; d <= 4; ++d) val = qMax(val, pk.value(k + d, -999.0));
                double snr = val - noise;

                double prevChan = -999.0, nextChan = -999.0;
                for (int d = -4; d <= 4; ++d) {
                    prevChan = qMax(prevChan, pk.value(k - 10 + d, -999.0));
                    nextChan = qMax(nextChan, pk.value(k + 10 + d, -999.0));
                }

                if (snr >= minSnr && val >= prevChan && val > nextChan) {
                    double mhz = k / 100.0;
                    bool ex = false;
                    for (auto &s : m_stations) {
                        if (std::abs(s.freqMhz - mhz) < 0.08) {
                            s.freqMhz = mhz;
                            s.signalDb = snr;
                            ex = true;
                        }
                    }
                    if (!ex) m_stations.append({QString("FM %1").arg(mhz, 0, 'f', 1), mhz, snr});
                }
            }
            saveStations();
            refreshStationList();
            m_scanStatusLabel->setText(QString("Brzi Scan završen — pronađeno %1 stanica.").arg(m_stations.size()));
        }
        m_scanProgress->setValue(100);
        m_scanBtn->setEnabled(true);
        m_rdsScanBtn->setEnabled(true);
        m_stopScanBtn->setEnabled(false);
    });

    int scanGain = m_agcBtn->isChecked() ? 20 : effectiveGainDb();
    QStringList args;
    args << "-f" << "87.5M:108.0M:10k" << "-g" << QString::number(scanGain)
    << "-p" << QString::number(m_ppmSpin->value()) << "-i" << "4" << "-1" << "/tmp/qwave_fm.csv";
    p->start("rtl_power", args);
}

void FmWindow::onStartRdsDeepScan() {
    stopFm();
    m_isDeepScanning = true;
    m_abortScan = false;
    m_scanBtn->setEnabled(false);
    m_rdsScanBtn->setEnabled(false);
    m_stopScanBtn->setEnabled(true);
    m_scanProgress->setValue(5);
    m_scanStatusLabel->setText("RDS Deep Scan (1/2): Tražim sve FM nosioce...");
    QFile::remove("/tmp/qwave_fm.csv");

    auto *p = new QProcess(this);
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p](int, QProcess::ExitStatus) {
        p->deleteLater();
        QFile f("/tmp/qwave_fm.csv");
        if (m_abortScan || !f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            m_isDeepScanning = false;
            m_scanBtn->setEnabled(true);
            m_rdsScanBtn->setEnabled(true);
            m_stopScanBtn->setEnabled(false);
            return;
        }

        QMap<int, double> pk;
        while (!f.atEnd()) {
            QStringList c = QString::fromUtf8(f.readLine()).split(',');
            double f0 = c.value(2).toDouble(), st = c.value(4).toDouble();
            for (int i = 6; i < c.size(); ++i) {
                int k = qRound(((f0 + (i - 6) * st) / 1e6) * 100.0);
                double db = c.value(i).toDouble();
                if (k >= 8750 && k <= 10800 && db > pk.value(k, -999.0)) pk.insert(k, db);
            }
        }
        QList<double> v = pk.values();
        std::sort(v.begin(), v.end());
        double noise = v.isEmpty() ? -30.0 : v.value(v.size() / 2);
        double minSnr = m_minSnrSpin->value();

        for (int k = 8750; k <= 10800; k += 10) {
            double val = -999.0;
            for (int d = -4; d <= 4; ++d) val = qMax(val, pk.value(k + d, -999.0));
            double snr = val - noise;

            double prevChan = -999.0, nextChan = -999.0;
            for (int d = -4; d <= 4; ++d) {
                prevChan = qMax(prevChan, pk.value(k - 10 + d, -999.0));
                nextChan = qMax(nextChan, pk.value(k + 10 + d, -999.0));
            }

            if (snr >= minSnr && val >= prevChan && val > nextChan) {
                double mhz = k / 100.0;
                bool ex = false;
                for (auto &s : m_stations) {
                    if (std::abs(s.freqMhz - mhz) < 0.08) {
                        s.freqMhz = mhz;
                        s.signalDb = snr;
                        ex = true;
                    }
                }
                if (!ex) m_stations.append({QString("FM %1").arg(mhz, 0, 'f', 1), mhz, snr});
            }
        }
        saveStations();
        refreshStationList();

        m_deepScanQueue.clear();
        for (int i = 0; i < m_stations.size(); ++i) {
            if (m_stations[i].signalDb >= minSnr) m_deepScanQueue.append(i);
        }
        m_deepScanPos = 0;
        scanNextRdsCandidate();
    });

    int scanGain = m_agcBtn->isChecked() ? 20 : effectiveGainDb();
    QStringList args;
    args << "-f" << "87.5M:108.0M:10k" << "-g" << QString::number(scanGain)
    << "-p" << QString::number(m_ppmSpin->value()) << "-i" << "4" << "-1" << "/tmp/qwave_fm.csv";
    p->start("rtl_power", args);
}

void FmWindow::scanNextRdsCandidate() {
    if (m_abortScan || !m_isDeepScanning || m_deepScanPos >= m_deepScanQueue.size()) {
        stopFm();
        m_isDeepScanning = false;
        saveStations();
        refreshStationList();
        m_scanProgress->setValue(100);
        m_scanBtn->setEnabled(true);
        m_rdsScanBtn->setEnabled(true);
        m_stopScanBtn->setEnabled(false);
        m_scanStatusLabel->setText(QString("RDS Deep Scan završen — sortirano %1 stanica.").arg(m_stations.size()));
        return;
    }

    int idx = m_deepScanQueue[m_deepScanPos];
    double freq = m_stations[idx].freqMhz;
    int pct = 20 + qRound((80.0 * m_deepScanPos) / qMax(1, m_deepScanQueue.size()));
    m_scanProgress->setValue(pct);
    m_scanStatusLabel->setText(QString("RDS Deep Scan (%1/%2): Očitavam RDS na %3 MHz...")
    .arg(m_deepScanPos + 1).arg(m_deepScanQueue.size()).arg(freq, 0, 'f', 2));

    tuneToFrequency(freq, true);

    QTimer::singleShot(3200, this, [this]() {
        if (!m_isDeepScanning) return;
        m_deepScanPos++;
        scanNextRdsCandidate();
    });
}

void FmWindow::onStopFmScan() {
    m_abortScan = true;
    m_isDeepScanning = false;
    QProcess::execute("killall", {"-9", "rtl_power"});
    stopFm();
    m_scanBtn->setEnabled(true);
    m_rdsScanBtn->setEnabled(true);
    m_stopScanBtn->setEnabled(false);
    m_scanStatusLabel->setText("Skeniranje prekinuto.");
}

void FmWindow::onStationDoubleClicked(QListWidgetItem *item) {
    int idx = item->data(Qt::UserRole).toInt();
    if (idx >= 0) tuneToFrequency(m_stations.value(idx).freqMhz, false);
}

void FmWindow::onClearStations() {
    m_stations.clear();
    saveStations();
    refreshStationList();
}
