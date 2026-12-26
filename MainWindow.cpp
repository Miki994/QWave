#include "MainWindow.h"
#include "SettingsDialog.h"
#include "EpgDialog.h"
#include "FmWindow.h"
#include "Lang.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QStyle>
#include <QDialog>
#include <QIcon>
#include <QFileInfo>
#include <QSysInfo>
#include <QRegularExpression>
#include <QMap>
#include <algorithm>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("QWave DVB-T2 Player");
    resize(1840, 1160);

    setStyleSheet(
        "QMainWindow, QWidget { background-color: #161920; color: #ecf0f1; font-size: 13px; }"
        "QFrame#bottomBar { background-color: #1f242e; border-top: 1px solid #2f3640; }"
        "QPushButton { background-color: #252b37; color: #ecf0f1; border: 1px solid #353b48; border-radius: 5px; padding: 6px 12px; font-weight: bold; }"
        "QPushButton:hover { background-color: #2f3640; border-color: #3498db; }"
        "QPushButton:checked { background-color: #2980b9; border-color: #3498db; color: white; }"
        "QDockWidget { color: #ecf0f1; font-weight: bold; }"
        "QDockWidget::title { background-color: #1f242e; padding: 6px 10px; border-bottom: 1px solid #2f3640; }"
        "QListWidget { background-color: #161920; border-left: 1px solid #2f3640; outline: none; padding: 4px; }"
        "QListWidget::item { padding: 5px 8px; border-radius: 4px; }"
        "QListWidget::item:selected { background-color: #2980b9; color: white; }"
        "QListWidget::item:hover:!selected { background-color: #1f242e; }"
        "QSlider::groove:horizontal { height: 6px; background: #2f3640; border-radius: 3px; }"
        "QSlider::handle:horizontal { width: 14px; height: 14px; margin: -4px 0; background: #3498db; border-radius: 7px; }"
    );

    auto *central = new QWidget(this);
    auto *vLay = new QVBoxLayout(central);
    vLay->setContentsMargins(0, 0, 0, 0);
    vLay->setSpacing(0);

    m_mpvWidget = new MpvWidget(this);
    m_mpvWidget->setMinimumSize(800, 450);
    vLay->addWidget(m_mpvWidget, 1);

    auto *bar = new QFrame(this);
    bar->setObjectName("bottomBar");
    auto *hLay = new QHBoxLayout(bar);
    hLay->setContentsMargins(10, 7, 10, 7);
    hLay->setSpacing(6);

    m_startBtn = new QPushButton(style()->standardIcon(QStyle::SP_MediaPlay), "Start");
    m_startBtn->setStyleSheet("QPushButton { background-color: #27ae60; border-color: #2ecc71; } QPushButton:hover { background-color: #2ecc71; }");
    m_stopBtn = new QPushButton(style()->standardIcon(QStyle::SP_MediaStop), "Stop");
    m_recBtn = new QPushButton("REC");
    m_epgBtn = new QPushButton("EPG");
    m_fmBtn = new QPushButton("FM");
    m_aboutBtn = new QPushButton("About");
    m_playlistToggleBtn = new QPushButton(style()->standardIcon(QStyle::SP_FileDialogListView), "Kanali");
    m_playlistToggleBtn->setCheckable(true);
    m_playlistToggleBtn->setChecked(true);
    m_fullscreenBtn = new QPushButton(style()->standardIcon(QStyle::SP_TitleBarMaxButton), "Ceo ekran");
    m_settingsBtn = new QPushButton(style()->standardIcon(QStyle::SP_FileDialogDetailedView), "Podešavanja");

    m_nowPlayingLabel = new QLabel();
    m_nowPlayingLabel->setMinimumWidth(140);
    m_nowPlayingLabel->setStyleSheet("background: transparent; color: #dcdde1; font-weight: bold; padding-left: 6px;");

    QString css = "QProgressBar { border: 1px solid #353b48; border-radius: 4px; background: #161920; color: #fff; text-align: center; font-size: 11px; font-weight: bold; } ";
    m_signalBar = new QProgressBar(); m_signalBar->setRange(0, 100); m_signalBar->setFixedSize(102, 24); m_signalBar->setFormat("Signal %p%");
    m_signalBar->setStyleSheet(css + "QProgressBar::chunk { background: #27ae60; border-radius: 3px; }");

    m_snrBar = new QProgressBar(); m_snrBar->setRange(0, 35); m_snrBar->setFixedSize(106, 24); m_snrBar->setFormat("SNR 0.0 dB");
    m_snrBar->setStyleSheet(css + "QProgressBar::chunk { background: #2980b9; border-radius: 3px; }");

    m_volumeSlider = new QSlider(Qt::Horizontal);
    m_volumeSlider->setRange(0, 100); m_volumeSlider->setValue(80); m_volumeSlider->setMaximumWidth(95);
    m_volumeSlider->setStyleSheet("background: transparent;");

    for (QWidget *w : {m_startBtn, m_stopBtn, m_recBtn, m_epgBtn, m_fmBtn, m_aboutBtn, m_playlistToggleBtn, m_fullscreenBtn, m_settingsBtn})
        hLay->addWidget(w);

        m_volLabel = new QLabel();
        m_volLabel->setStyleSheet("background: transparent; color: #95a5a6;");

        hLay->addWidget(m_nowPlayingLabel, 1);
        hLay->addWidget(m_signalBar);
        hLay->addWidget(m_snrBar);
        hLay->addWidget(m_volLabel);
        hLay->addWidget(m_volumeSlider);
        vLay->addWidget(bar);
        setCentralWidget(central);

        m_playlistDock = new QDockWidget(this);
        m_channelList = new QListWidget(m_playlistDock);
        m_playlistDock->setWidget(m_channelList);
        addDockWidget(Qt::RightDockWidgetArea, m_playlistDock);

        auto toggleCinemaFullscreen = [this, bar]() {
            if (isFullScreen()) {
                bar->show();
                m_playlistDock->setVisible(m_playlistToggleBtn->isChecked());
                showNormal();
            } else {
                bar->hide();
                m_playlistDock->hide();
                showFullScreen();
            }
        };

        connect(m_startBtn, &QPushButton::clicked, this, &MainWindow::onStartClicked);
        connect(m_stopBtn, &QPushButton::clicked, this, &MainWindow::onStopClicked);
        connect(m_recBtn, &QPushButton::clicked, this, &MainWindow::onRecClicked);
        connect(m_epgBtn, &QPushButton::clicked, this, &MainWindow::onEpgClicked);
        connect(m_fmBtn, &QPushButton::clicked, this, &MainWindow::onOpenFm);
        connect(m_aboutBtn, &QPushButton::clicked, this, &MainWindow::onAboutClicked);
        connect(m_settingsBtn, &QPushButton::clicked, this, &MainWindow::onOpenSettings);
        connect(m_playlistToggleBtn, &QPushButton::toggled, m_playlistDock, &QDockWidget::setVisible);
        connect(m_fullscreenBtn, &QPushButton::clicked, this, toggleCinemaFullscreen);
        connect(m_volumeSlider, &QSlider::valueChanged, m_mpvWidget, &MpvWidget::setVolume);
        connect(m_channelList, &QListWidget::itemClicked, this, &MainWindow::onChannelDoubleClicked);

        connect(m_mpvWidget, &MpvWidget::signalStatsUpdated, this, [this](int sig, double snr, bool lock) {
            m_signalBar->setValue(lock ? sig : 0);
            m_snrBar->setValue(lock ? qMin(35, int(snr)) : 0);
            m_snrBar->setFormat(lock ? QString("SNR %1 dB").arg(snr, 0, 'f', 1) : QWaveLang::tr("Nema signala", "No signal"));
        });

        connect(m_mpvWidget, &MpvWidget::mediaTitleChanged, this, [this](const QString &t) {
            m_currentStreamTitle = t;
            if (!m_activeChannel.name.isEmpty() && !m_activeChannel.isScrambled)
                m_nowPlayingLabel->setText(m_activeChannel.name + " | " + t);
        });

        connect(m_mpvWidget, &MpvWidget::recordingStateChanged, this, [this](bool rec, const QString &path) {
            m_recBtn->setText(rec ? "● REC" : "REC");
            m_recBtn->setStyleSheet(rec ? "background: #c0392b; color: white; border-color: #e74c3c;" : "");
            m_nowPlayingLabel->setText(rec ? QWaveLang::tr("SNIMANJE: ", "RECORDING: ") + QFileInfo(path).fileName() : m_activeChannel.name);
        });

        applyLanguage();
        reloadChannelList();
}
void MainWindow::applyLanguage() {
    m_playlistToggleBtn->setText(QWaveLang::tr("Kanali", "Channels"));
    m_fullscreenBtn->setText(QWaveLang::tr("Ceo ekran", "Fullscreen"));
    m_settingsBtn->setText(QWaveLang::tr("Podešavanja", "Settings"));
    m_volLabel->setText(QWaveLang::tr("Zvuk:", "Volume:"));
    m_playlistDock->setWindowTitle(QWaveLang::tr("Lista TV i Radio kanala", "TV & Radio Channels"));
    if (m_activeChannel.name.isEmpty())
        m_nowPlayingLabel->setText(QWaveLang::tr("Spremno", "Ready"));
    if (m_snrBar->value() == 0)
        m_snrBar->setFormat(QWaveLang::tr("Nema signala", "No signal"));
    reloadChannelList();
}

void MainWindow::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape && isFullScreen()) {
        if (auto *bar = findChild<QFrame *>("bottomBar")) bar->show();
        m_playlistDock->setVisible(m_playlistToggleBtn->isChecked());
        showNormal();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_F || event->key() == Qt::Key_F11) {
        m_fullscreenBtn->click();
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::reloadChannelList() {
    m_channelList->clear();
    QRegularExpression freqRx(R"(^\d+\.\d+MHz#\d+$)");
    QMap<QString, ChannelInfo> cleanMap;

    auto confList = ChannelStorage::parseDvbZapConf(ChannelStorage::dvbConfPath());
    for (const auto &c : ChannelStorage::loadChannels()) {
        if (freqRx.match(c.name).hasMatch()) continue;
        QString key = c.serviceId > 0 ? QString("%1_%2").arg(c.frequency).arg(c.serviceId)
        : QString("%1_%2").arg(c.frequency).arg(c.name);
        cleanMap[key] = c;
    }
    for (const auto &c : confList) {
        if (freqRx.match(c.name).hasMatch()) continue;
        QString key = c.serviceId > 0 ? QString("%1_%2").arg(c.frequency).arg(c.serviceId)
        : QString("%1_%2").arg(c.frequency).arg(c.name);
        if (cleanMap.contains(key)) {
            if (c.isScrambled) cleanMap[key].isScrambled = true;
            if (!c.provider.isEmpty()) cleanMap[key].provider = c.provider;
        } else {
            cleanMap[key] = c;
        }
    }

    m_channels = cleanMap.values();
    std::sort(m_channels.begin(), m_channels.end(), [](const ChannelInfo &a, const ChannelInfo &b) {
        if (a.frequency != b.frequency) return a.frequency < b.frequency;
        if (a.isScrambled != b.isScrambled) return !a.isScrambled;
        return a.serviceId < b.serviceId;
    });

    auto addGrp = [&](const QString &t, const char *col, bool radio) {
        auto *h = new QListWidgetItem(t);
        h->setFlags(Qt::NoItemFlags);
        h->setForeground(QColor(col));
        m_channelList->addItem(h);

        long lastFreq = -1;
        for (int i = 0; i < m_channels.size(); ++i) {
            const auto &c = m_channels[i];
            if (c.isRadio != radio) continue;
            if (c.frequency != lastFreq) {
                lastFreq = c.frequency;
                long mhz = c.frequency / 1000000;
                int ch = (mhz >= 474 && mhz <= 690) ? (21 + (mhz - 474) / 8) : 0;
                QString prov = c.provider.isEmpty() ? "" : (" " + c.provider);
                QString hdr = ch > 0 ? QString(" ▸ MUX%1 Ch %2 (%3 MHz)").arg(prov).arg(ch).arg(mhz)
                : QString(" ▸ MUX%1 (%2 MHz)").arg(prov).arg(mhz);
                auto *mh = new QListWidgetItem(hdr);
                mh->setFlags(Qt::NoItemFlags);
                mh->setForeground(QColor("#7f8c8d"));
                m_channelList->addItem(mh);
            }
            QString ico = c.isRadio ? "📻" : (c.isScrambled ? "🔒" : "📺");
            auto *it = new QListWidgetItem(QString("   %1 %2").arg(ico, c.name));
            it->setData(Qt::UserRole, i);
            if (c.isScrambled) it->setForeground(QColor("#e74c3c"));
            m_channelList->addItem(it);
        }
    };
    addGrp(QWaveLang::tr("── 📺 TV KANALI ──", "── 📺 TV CHANNELS ──"), "#3498db", false);
    addGrp(QWaveLang::tr("── 📻 UHF RADIO KANALI ──", "── 📻 UHF RADIO CHANNELS ──"), "#e67e22", true);
}

void MainWindow::onAboutClicked() {
    QDialog dlg(this);
    dlg.setWindowTitle(QWaveLang::tr("O programu QWave", "About QWave"));
    dlg.setFixedSize(580, 440);
    dlg.setStyleSheet(
        "QDialog { background-color: #161920; color: #ecf0f1; }"
        "QFrame#card { background-color: #1f242e; border: 1px solid #2f3640; border-radius: 8px; }"
        "QLabel { color: #dcdde1; font-size: 13px; background: transparent; }"
        "QPushButton { background-color: #2980b9; color: white; border: none; border-radius: 5px; padding: 8px 24px; font-weight: bold; }"
        "QPushButton:hover { background-color: #3498db; }"
    );

    auto *lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(20, 20, 20, 18);
    lay->setSpacing(14);

    auto *hdrRow = new QHBoxLayout();
    auto *icoLbl = new QLabel();
    icoLbl->setPixmap(QIcon(":/qwave.svg").pixmap(56, 56));
    auto *titleLbl = new QLabel(QString(
        "<div style='font-size:20px; font-weight:bold; color:#ffffff;'>QWave <span style='color:#3498db;'>v1.0</span></div>"
        "<div style='font-size:13px; color:#2ecc71; font-weight:bold;'>%1</div>"
        "<div style='font-size:12px; color:#95a5a6; margin-top:2px;'>%2</div>"
    ).arg(
        QWaveLang::tr("Moderan DVB-T2 Player + FM / RDS Radio", "Modern DVB-T2 Player + FM / RDS Radio"),
          QWaveLang::tr("Digitalna zemaljska televizija, UHF radio, EPG vodič i snimanje (.ts)", "Digital Terrestrial TV, UHF Radio, EPG Guide & Recording (.ts)")
    ));
    hdrRow->addWidget(icoLbl);
    hdrRow->addSpacing(12);
    hdrRow->addWidget(titleLbl, 1);
    lay->addLayout(hdrRow);

    auto *card = new QFrame();
    card->setObjectName("card");
    auto *cLay = new QVBoxLayout(card);
    cLay->setContentsMargins(16, 14, 16, 14);
    cLay->setSpacing(10);

    auto *libsLbl = new QLabel(QString(
        "<b style='color:#3498db;'>%1</b><br>"
        "• <b>GUI Framework:</b> Qt %2 (C++23, Widgets, SVG)<br>"
        "• <b>Video &amp; Audio Engine:</b> libmpv, FFmpeg (libavcodec / libavformat)<br>"
        "• <b>DVB-T2 &amp; SDR Backend:</b> Linux DVBv5 API (v4l-utils), rtl-sdr, ALSA / PipeWire"
    ).arg(QWaveLang::tr("Korišćene biblioteke i paketi:", "Libraries & Frameworks:"), QString::fromLatin1(qVersion())));
    libsLbl->setWordWrap(true);
    cLay->addWidget(libsLbl);

    auto *sysLbl = new QLabel(QString(
        "<b style='color:#e67e22;'>%1</b><br>"
        "• <b>%2:</b> %3 (%4)<br>"
        "• <b>Linux Kernel:</b> %5 (%6)"
    ).arg(
        QWaveLang::tr("Sistemsko okruženje:", "System Environment:"),
          QWaveLang::tr("Operativni sistem", "Operating System"),
          QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(),
          QSysInfo::kernelType(), QSysInfo::kernelVersion()
    ));
    sysLbl->setWordWrap(true);
    cLay->addWidget(sysLbl);

    auto *authLbl = new QLabel(QString(
        "<b style='color:#2ecc71;'>%1:</b> Miroslav Loner<br>"
        "<span style='font-size:11px; color:#7f8c8d;'>%2</span>"
    ).arg(
        QWaveLang::tr("Autor projekta", "Author"),
          QWaveLang::tr("Razvijeno za Linux desktop okruženja (Wayland / X11)", "Built for Linux desktop environments (Wayland / X11)")
    ));
    cLay->addWidget(authLbl);

    lay->addWidget(card, 1);

    auto *btnRow = new QHBoxLayout();
    auto *okBtn = new QPushButton(QWaveLang::tr("Zatvori", "Close"));
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    btnRow->addStretch();
    btnRow->addWidget(okBtn);
    lay->addLayout(btnRow);

    dlg.exec();
}

void MainWindow::onStartClicked() {
    if (m_fmWindow && m_fmWindow->isVisible()) m_fmWindow->stopFm();
    if (m_channels.isEmpty()) { onOpenSettings(); return; }
    auto *item = m_channelList->currentItem();
    int idx = (item && item->data(Qt::UserRole).isValid()) ? item->data(Qt::UserRole).toInt() : -1;
    if (idx < 0) {
        for (int r = 0; r < m_channelList->count(); ++r)
            if (m_channelList->item(r)->data(Qt::UserRole).isValid()) { m_channelList->setCurrentRow(r); idx = m_channelList->item(r)->data(Qt::UserRole).toInt(); break; }
    }
    if (idx < 0 || idx >= m_channels.size()) return;
    m_activeChannel = m_channels[idx];
    m_currentStreamTitle.clear();

    if (m_activeChannel.isScrambled) {
        m_nowPlayingLabel->setStyleSheet("background: transparent; color: #e74c3c; font-weight: bold; padding-left: 6px;");
        m_nowPlayingLabel->setText("🔒 " + m_activeChannel.name);
    } else {
        m_nowPlayingLabel->setStyleSheet("background: transparent; color: #dcdde1; font-weight: bold; padding-left: 6px;");
        m_nowPlayingLabel->setText((m_activeChannel.isRadio ? "UHF Radio: " : QWaveLang::tr("Gledate: ", "Watching: ")) + m_activeChannel.name);
    }

    QString zap = m_activeChannel.zapName.isEmpty() ? m_activeChannel.name : m_activeChannel.zapName;
    int adapter = m_settingsDialog ? m_settingsDialog->selectedAdapter() : 0;
    int frontend = m_settingsDialog ? m_settingsDialog->selectedFrontend() : 0;
    m_mpvWidget->playDvbChannel(zap, ChannelStorage::dvbConfPath(), adapter, frontend, m_activeChannel.serviceId, m_activeChannel.isRadio, m_activeChannel.isScrambled);
}

void MainWindow::onStopClicked() {
    m_mpvWidget->stopPlayback();
    m_activeChannel = {};
    m_nowPlayingLabel->setStyleSheet("background: transparent; color: #dcdde1; font-weight: bold; padding-left: 6px;");
    m_nowPlayingLabel->setText(QWaveLang::tr("Zaustavljeno", "Stopped"));
}

void MainWindow::onRecClicked() { QString p; if (!m_activeChannel.name.isEmpty()) m_mpvWidget->toggleRecording(m_activeChannel.name, p); }

void MainWindow::onEpgClicked() {
    if (!m_epgDialog) {
        m_epgDialog = new EpgDialog(this);
        m_epgDialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(m_epgDialog, &QObject::destroyed, this, [this]() { m_epgDialog = nullptr; });
    }
    m_epgDialog->setCurrentChannel(m_activeChannel, m_currentStreamTitle);
    m_epgDialog->show();
}

void MainWindow::onOpenFm() {
    onStopClicked();
    if (!m_fmWindow) {
        m_fmWindow = new FmWindow(this);
        m_fmWindow->setAttribute(Qt::WA_DeleteOnClose);
        connect(m_fmWindow, &QObject::destroyed, this, [this]() { m_fmWindow = nullptr; });
    }
    m_fmWindow->show();
}

void MainWindow::onChannelDoubleClicked(QListWidgetItem *it) {
    if (it && it->data(Qt::UserRole).isValid()) {
        m_channelList->setCurrentItem(it);
        onStartClicked();
    }
}

void MainWindow::onOpenSettings() {
    onStopClicked();
    if (!m_settingsDialog) {
        m_settingsDialog = new SettingsDialog(this);
        connect(m_settingsDialog, &SettingsDialog::channelsDatabaseUpdated, this, &MainWindow::reloadChannelList);
        connect(m_settingsDialog, &SettingsDialog::singleChannelDetected, this, [this](const ChannelInfo &) { reloadChannelList(); });
        connect(m_settingsDialog, &SettingsDialog::languageChanged, this, &MainWindow::applyLanguage);
    }
    m_settingsDialog->show();
    m_settingsDialog->raise();
    m_settingsDialog->activateWindow();
}
