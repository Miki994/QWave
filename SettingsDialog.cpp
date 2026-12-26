#include "SettingsDialog.h"
#include "Lang.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QFile>
#include <QDir>
#include <QTextStream>
#include <QRegularExpression>
#include <QMap>
#include <QSet>
#include <QShowEvent>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/dvb/frontend.h>

static QSet<long> s_detectedWeakFreqs;
static QSet<long> s_foundFreqs;
static long s_currentScanFreq = 0;
static bool s_isRetryPass = false;

SettingsDialog::SettingsDialog(QWidget *parent) : QDialog(parent) {
    resize(750, 640);
    m_scanProcess = new QProcess(this);

    setStyleSheet(
        "QDialog, QWidget { background-color: #161920; color: #ecf0f1; font-size: 13px; }"
        "QGroupBox { background-color: #1f242e; border: 1px solid #2f3640; border-radius: 8px; margin-top: 12px; padding: 14px 12px 12px 12px; font-weight: bold; color: #3498db; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 14px; padding: 0 6px; }"
        "QComboBox { background-color: #161920; color: #ecf0f1; border: 1px solid #353b48; border-radius: 5px; padding: 6px 10px; }"
        "QComboBox:hover { border-color: #3498db; }"
        "QComboBox QAbstractItemView { background-color: #1f242e; color: #ecf0f1; selection-background-color: #2980b9; }"
        "QPushButton { background-color: #252b37; color: #ecf0f1; border: 1px solid #353b48; border-radius: 5px; padding: 7px 14px; font-weight: bold; }"
        "QPushButton:hover { background-color: #2f3640; border-color: #3498db; }"
        "QPushButton:disabled { background-color: #1a1e26; color: #57606f; border-color: #262b36; }"
        "QTextEdit { background-color: #11141a; color: #dcdde1; border: 1px solid #2f3640; border-radius: 6px; font-family: monospace; font-size: 12px; padding: 6px; }"
        "QCheckBox { background: transparent; color: #dcdde1; spacing: 6px; }"
        "QLabel { background: transparent; color: #dcdde1; }"
    );

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 14, 16, 14);
    lay->setSpacing(10);

    m_langBox = new QGroupBox();
    auto *langLay = new QHBoxLayout(m_langBox);
    m_langLbl = new QLabel();
    m_langCombo = new QComboBox();
    m_langCombo->addItem("Srpski (RS)", false);
    m_langCombo->addItem("English (EN)", true);
    m_langCombo->setCurrentIndex(QWaveLang::isEnglish() ? 1 : 0);
    langLay->addWidget(m_langLbl);
    langLay->addWidget(m_langCombo, 1);
    lay->addWidget(m_langBox);

    m_hwBox = new QGroupBox();
    auto *hwLay = new QHBoxLayout(m_hwBox);
    m_deviceCombo = new QComboBox();
    m_refreshDevBtn = new QPushButton();
    hwLay->addWidget(m_deviceCombo, 1);
    hwLay->addWidget(m_refreshDevBtn);
    lay->addWidget(m_hwBox);

    m_scBox = new QGroupBox();
    auto *scLay = new QVBoxLayout(m_scBox);
    scLay->setSpacing(10);

    auto *r0 = new QHBoxLayout();
    m_countryLbl = new QLabel();
    m_countryCombo = new QComboBox();
    m_refreshTablesBtn = new QPushButton();
    r0->addWidget(m_countryLbl);
    r0->addWidget(m_countryCombo, 1);
    r0->addWidget(m_refreshTablesBtn);
    scLay->addLayout(r0);

    auto *r1 = new QHBoxLayout();
    m_muxLbl = new QLabel();
    m_regionCombo = new QComboBox();
    m_scanRegionBtn = new QPushButton();
    m_scanRegionBtn->setStyleSheet("QPushButton { background-color: #27ae60; border-color: #2ecc71; color: white; } QPushButton:disabled { background-color: #1a1e26; color: #57606f; }");
    r1->addWidget(m_muxLbl);
    r1->addWidget(m_regionCombo, 1);
    r1->addWidget(m_scanRegionBtn);
    scLay->addLayout(r1);

    auto *r2 = new QHBoxLayout();
    m_blindScanBtn = new QPushButton();
    m_blindScanBtn->setStyleSheet("QPushButton { background-color: #2980b9; border-color: #3498db; color: white; } QPushButton:disabled { background-color: #1a1e26; color: #57606f; }");
    m_includeVhfCheck = new QCheckBox("VHF (E5–E12)");
    m_stopScanBtn = new QPushButton("Stop");
    m_stopScanBtn->setStyleSheet("QPushButton { background-color: #c0392b; border-color: #e74c3c; color: white; } QPushButton:disabled { background-color: #1a1e26; color: #57606f; }");
    m_stopScanBtn->setEnabled(false);
    r2->addWidget(m_blindScanBtn, 1);
    r2->addWidget(m_includeVhfCheck);
    r2->addWidget(m_stopScanBtn);
    scLay->addLayout(r2);

    auto *muxBar = new QFrame();
    muxBar->setStyleSheet("QFrame { background-color: #161920; border: 1px solid #353b48; border-radius: 6px; }");
    auto *mbLay = new QHBoxLayout(muxBar);
    mbLay->setContentsMargins(10, 7, 10, 7);

    m_muxMiniLabel = new QLabel();
    m_muxMiniLabel->setStyleSheet("border: none; color: #2ecc71; font-weight: bold;");

    QString css = "QProgressBar { border: 1px solid #353b48; border-radius: 4px; background: #11141a; color: #fff; text-align: center; font-size: 11px; font-weight: bold; } ";
    m_scanSigBar = new QProgressBar();
    m_scanSigBar->setRange(0, 1000);
    m_scanSigBar->setFixedSize(122, 22);
    m_scanSigBar->setStyleSheet(css + "QProgressBar::chunk { background: #27ae60; border-radius: 3px; }");

    m_scanSnrBar = new QProgressBar();
    m_scanSnrBar->setRange(0, 350);
    m_scanSnrBar->setFixedSize(134, 22);
    m_scanSnrBar->setStyleSheet(css + "QProgressBar::chunk { background: #2980b9; border-radius: 3px; }");

    mbLay->addWidget(m_muxMiniLabel, 1);
    mbLay->addWidget(m_scanSigBar);
    mbLay->addWidget(m_scanSnrBar);
    scLay->addWidget(muxBar);

    m_scanStatusLabel = new QLabel();
    m_scanStatusLabel->setStyleSheet("color: #95a5a6; font-weight: bold;");
    scLay->addWidget(m_scanStatusLabel);

    m_scanProgressBar = new QProgressBar();
    m_scanProgressBar->setRange(0, 100);
    m_scanProgressBar->setValue(0);
    m_scanProgressBar->setFixedHeight(20);
    m_scanProgressBar->setStyleSheet(css + "QProgressBar::chunk { background: #e67e22; border-radius: 3px; }");
    scLay->addWidget(m_scanProgressBar);

    m_scanLog = new QTextEdit();
    m_scanLog->setReadOnly(true);
    scLay->addWidget(m_scanLog, 1);
    lay->addWidget(m_scBox, 1);

    auto *dbRow = new QHBoxLayout();
    m_clearDbBtn = new QPushButton();
    m_closeBtn = new QPushButton();
    m_dbLbl = new QLabel();
    m_dbLbl->setStyleSheet("color: #7f8c8d; font-size: 12px;");
    dbRow->addWidget(m_dbLbl, 1);
    dbRow->addWidget(m_clearDbBtn);
    dbRow->addWidget(m_closeBtn);
    lay->addLayout(dbRow);

    connect(m_langCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SettingsDialog::onLanguageChanged);
    connect(m_refreshDevBtn, &QPushButton::clicked, this, &SettingsDialog::refreshDevices);
    connect(m_refreshTablesBtn, &QPushButton::clicked, this, &SettingsDialog::loadRegionTables);
    connect(m_countryCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SettingsDialog::onCountryChanged);
    connect(m_scanRegionBtn, &QPushButton::clicked, this, &SettingsDialog::onScanRegionClicked);
    connect(m_blindScanBtn, &QPushButton::clicked, this, &SettingsDialog::onBlindScanClicked);
    connect(m_stopScanBtn, &QPushButton::clicked, this, &SettingsDialog::onStopScanClicked);
    connect(m_clearDbBtn, &QPushButton::clicked, this, &SettingsDialog::onClearDatabaseClicked);
    connect(m_closeBtn, &QPushButton::clicked, this, &QDialog::close);
    connect(m_scanProcess, &QProcess::readyReadStandardOutput, this, &SettingsDialog::onScanOutput);
    connect(m_scanProcess, &QProcess::readyReadStandardError, this, &SettingsDialog::onScanOutput);
    connect(m_scanProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, &SettingsDialog::onScanFinished);

    applyLanguage();
    refreshDevices();
    loadRegionTables();
}

void SettingsDialog::applyLanguage() {
    setWindowTitle(QWaveLang::tr("QWave - Podešavanja tjunera i napredno skeniranje", "QWave - Tuner Settings & Advanced Channel Scan"));
    m_langBox->setTitle(QWaveLang::tr("0. Jezik interfejsa / Interface Language", "0. Interface Language"));
    m_langLbl->setText(QWaveLang::tr("Izaberite jezik:", "Select Language:"));
    m_hwBox->setTitle(QWaveLang::tr("1. DVB-T2 Hardver i tjuner", "1. DVB-T2 Hardware & Tuner"));
    m_refreshDevBtn->setText(QWaveLang::tr("Osveži uređaje", "Refresh Devices"));
    m_scBox->setTitle(QWaveLang::tr("2. Napredno skeniranje kanala (Deep Lock + Instant Save)", "2. Advanced Channel Scan (Deep Lock + Instant Save)"));
    m_countryLbl->setText(QWaveLang::tr("Država:", "Country:"));
    m_muxLbl->setText("MUX:");
    m_refreshTablesBtn->setText(QWaveLang::tr("Osveži JSON", "Reload JSON"));
    m_scanRegionBtn->setText(QWaveLang::tr("Skeniraj region / MUX", "Scan Region / MUX"));
    m_blindScanBtn->setText(QWaveLang::tr("EU Blind Scan (UHF E21–E48)", "EU Blind Scan (UHF E21–E48)"));
    m_muxMiniLabel->setText(QWaveLang::tr("MUX: Spreman", "MUX: Ready"));
    m_scanSigBar->setFormat(QWaveLang::tr("Jačina 0.0%", "Signal 0.0%"));
    m_scanSnrBar->setFormat(QWaveLang::tr("Kvalitet 0.0 dB", "Quality 0.0 dB"));
    m_scanStatusLabel->setText(QWaveLang::tr("Spremno za skeniranje.", "Ready to scan."));
    m_scanProgressBar->setFormat(QWaveLang::tr("Napredak skeniranja: %p%", "Scan Progress: %p%"));
    m_clearDbBtn->setText(QWaveLang::tr("Obriši sve kanale", "Clear All Channels"));
    m_closeBtn->setText(QWaveLang::tr("Zatvori", "Close"));
    m_dbLbl->setText(QWaveLang::tr("Baza: ", "Database: ") + ChannelStorage::jsonDbPath());
}

void SettingsDialog::onLanguageChanged(int index) {
    bool en = m_langCombo->itemData(index).toBool();
    QWaveLang::setEnglish(en);
    applyLanguage();
    refreshDevices();
    emit languageChanged();
}
void SettingsDialog::showEvent(QShowEvent *e) {
    QDialog::showEvent(e);
    if (m_scanProcess->state() == QProcess::NotRunning) refreshDevices();
}

int SettingsDialog::selectedAdapter() const { return m_deviceCombo->currentData().value<QPair<int, int>>().first; }
int SettingsDialog::selectedFrontend() const { return m_deviceCombo->currentData().value<QPair<int, int>>().second; }

void SettingsDialog::refreshDevices() {
    m_deviceCombo->clear();
    QProcess::startDetached("pkill", {"-9", "-x", "dvbv5-zap"});
    for (int a = 0; a < 4; ++a) {
        for (int f = 0; f < 4; ++f) {
            QByteArray p = QString("/dev/dvb/adapter%1/frontend%2").arg(a).arg(f).toUtf8();
            int fd = ::open(p.constData(), O_RDONLY | O_NONBLOCK);
            if (fd < 0) continue;
            struct dvb_frontend_info info{};
            if (::ioctl(fd, FE_GET_INFO, &info) >= 0) {
                QString lbl = QString("Adapter %1 / Frontend %2: %3").arg(a).arg(f).arg(info.name);
                m_deviceCombo->addItem(lbl, QVariant::fromValue(QPair<int, int>(a, f)));
            }
            ::close(fd);
        }
    }
    if (m_deviceCombo->count() == 0)
        m_deviceCombo->addItem(QWaveLang::tr("Nije pronađen DVB tjuner", "No DVB tuner found"), QVariant::fromValue(QPair<int, int>(0, 0)));
}

void SettingsDialog::loadRegionTables() {
    m_countryCombo->blockSignals(true);
    m_countryCombo->clear();
    m_euCountries = QJsonArray();

    QFile f(QCoreApplication::applicationDirPath() + "/eu_dvbt2_muxes.json");
    if (f.open(QIODevice::ReadOnly))
        m_euCountries = QJsonDocument::fromJson(f.readAll()).object().value("countries").toArray();

    for (int i = 0; i < m_euCountries.size(); ++i)
        m_countryCombo->addItem(m_euCountries[i].toObject().value("name").toString(), i);

    m_countryCombo->addItem(QWaveLang::tr("🐧 Linux Sistemske tabele (/usr/share/dvb)", "🐧 Linux System DVB Tables (/usr/share/dvb)"), -1);
    m_countryCombo->blockSignals(false);
    if (m_countryCombo->count() > 0) {
        m_countryCombo->setCurrentIndex(0);
        onCountryChanged(0);
    }
}

void SettingsDialog::onCountryChanged(int index) {
    m_regionCombo->clear();
    int idx = m_countryCombo->itemData(index).toInt();
    if (idx >= 0 && idx < m_euCountries.size()) {
        for (const auto &v : m_euCountries[idx].toObject().value("muxes").toArray()) {
            QJsonObject m = v.toObject();
            m_regionCombo->addItem(m.value("name").toString(), "CUSTOM:" + m.value("freqs").toString());
        }
        for (int ch = 21; ch <= 48; ++ch)
            m_regionCombo->addItem(QString("UHF Ch %1 (%2 MHz)").arg(ch).arg(474 + (ch - 21) * 8), QString("CH:%1").arg(ch));
    } else {
        for (const QString &base : {"/usr/share/dvb/dvb-t", "/usr/share/dvbv5/dvb-t"}) {
            QDir dir(base);
            for (const QString &fn : dir.entryList(QDir::Files, QDir::Name))
                m_regionCombo->addItem(fn, dir.filePath(fn));
        }
    }
}

QString SettingsDialog::createInitialMuxFile(const QString &mode) {
    QString path = "/tmp/qwave_mux.txt";
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) return {};
    QTextStream out(&f);
    m_totalMuxCount = 0;
    auto add = [&](long hz, long bw = 8000000) {
        m_totalMuxCount++;
        out << "[CHANNEL]\n\tDELIVERY_SYSTEM = DVBT2\n\tFREQUENCY = " << hz
        << "\n\tBANDWIDTH_HZ = " << bw << "\n\tMODULATION = QAM/AUTO\n\tTRANSMISSION_MODE = AUTO\n\n";
    };

    if (mode == "AVALA") { for (long hz : {482000000L, 530000000L, 666000000L}) add(hz); }
    else if (mode.startsWith("CH:")) add((474 + (mode.mid(3).toInt() - 21) * 8) * 1000000L);
    else if (mode.startsWith("CUSTOM:")) { for (const QString &s : mode.mid(7).split(',', Qt::SkipEmptyParts)) add(s.toLong()); }
    else {
        if (mode == "BLIND" && m_includeVhfCheck->isChecked())
            for (int c = 5; c <= 12; ++c) add((177500000L + (c - 5) * 7000000L), 7000000);
            for (int c = 21; c <= 48; ++c) add((474 + (c - 21) * 8) * 1000000L);
    }
    return path;
}

void SettingsDialog::startScanWithTable(const QString &tbl) {
    if (m_scanProcess->state() != QProcess::NotRunning || tbl.isEmpty()) return;
    QProcess::startDetached("pkill", {"-9", "-x", "dvbv5-zap"});
    QFile::remove("/tmp/qwave_scan_out.conf");
    QFile::remove("/tmp/qwave_scan_retry.conf");

    s_detectedWeakFreqs.clear();
    s_foundFreqs.clear();
    s_currentScanFreq = 0;
    s_isRetryPass = false;

    m_abortScan = false;
    m_foundLiveCount = 0;
    m_scanLog->clear();
    m_scanProgressBar->setValue(0);
    m_scanSigBar->setValue(0);
    m_scanSigBar->setFormat(QWaveLang::tr("Jačina 0.0%", "Signal 0.0%"));
    m_scanSnrBar->setValue(0);
    m_scanSnrBar->setFormat(QWaveLang::tr("Kvalitet 0.0 dB", "Quality 0.0 dB"));
    m_muxMiniLabel->setText(QWaveLang::tr("MUX: Zaključavanje...", "MUX: Locking..."));
    m_scanRegionBtn->setEnabled(false);
    m_blindScanBtn->setEnabled(false);
    m_stopScanBtn->setEnabled(true);
    m_scanStatusLabel->setText(QWaveLang::tr("Duboko skeniranje u toku (Deep Lock)...", "Deep scan in progress (Deep Lock)..."));

    QStringList args = {
        "-oL", "-eL", "dvbv5-scan",
        "-a", QString::number(selectedAdapter()),
        "-f", QString::number(selectedFrontend()),
        "-T", "6", "-N",
        "-o", "/tmp/qwave_scan_out.conf", tbl
    };
    m_scanProcess->start("stdbuf", args);
}

void SettingsDialog::onScanRegionClicked() {
    QString v = m_regionCombo->currentData().toString();
    bool b = (v == "AVALA" || v == "SRB" || v.startsWith("CH:") || v.startsWith("CUSTOM:"));
    if (!b) m_totalMuxCount = 10;
    startScanWithTable(b ? createInitialMuxFile(v) : v);
}

void SettingsDialog::onBlindScanClicked() { startScanWithTable(createInitialMuxFile("BLIND")); }

void SettingsDialog::onStopScanClicked() {
    m_abortScan = true;
    if (m_scanProcess->state() != QProcess::NotRunning) {
        m_scanProcess->terminate();
        if (!m_scanProcess->waitForFinished(400)) {
            m_scanProcess->kill();
            m_scanProcess->waitForFinished(150);
        }
    }
    m_scanRegionBtn->setEnabled(true);
    m_blindScanBtn->setEnabled(true);
    m_stopScanBtn->setEnabled(false);
    m_scanStatusLabel->setText(QWaveLang::tr("Zaustavljeno — čuvam do sada pronađene kanale...", "Stopped — saving channels found so far..."));
    onScanFinished(0, QProcess::NormalExit);
}
void SettingsDialog::onScanOutput() {
    QString css = "QProgressBar { border: 1px solid #353b48; border-radius: 4px; background: #11141a; color: #fff; text-align: center; font-size: 11px; font-weight: bold; } ";
    QString txt = QString::fromUtf8(m_scanProcess->readAllStandardOutput() + m_scanProcess->readAllStandardError());

    for (const QString &l : txt.split('\n', Qt::SkipEmptyParts)) {
        QString line = l.trimmed();
        if (auto m = QRegularExpression(R"(Scanning frequency #(\d+)\s+(\d+))").match(line); m.hasMatch()) {
            int cur = m.captured(1).toInt();
            s_currentScanFreq = m.captured(2).toLong();
            long mhz = s_currentScanFreq / 1000000;
            int ch = (mhz >= 474 && mhz <= 690) ? (21 + (mhz - 474) / 8) : 0;
            m_muxMiniLabel->setText(ch > 0 ? QString("MUX: Ch %1 (%2 MHz)").arg(ch).arg(mhz) : QString("MUX: %1 MHz").arg(mhz));
            if (m_totalMuxCount > 0 && !s_isRetryPass)
                m_scanProgressBar->setValue(qMin(90, (cur * 100) / m_totalMuxCount));
            m_scanStatusLabel->setText(QString("%1 MUX %2 / %3  |  %4: %5")
                .arg(s_isRetryPass ? QWaveLang::tr("[Drugi prolaz]", "[Retry pass]") : QWaveLang::tr("Skeniram", "Scanning"))
                .arg(cur).arg(m_totalMuxCount)
                .arg(QWaveLang::tr("Sačuvano uživo", "Live saved"))
                .arg(m_foundLiveCount));
            m_scanLog->append(QString("🔎 %1 %2...").arg(s_isRetryPass ? "[Retry]" : QWaveLang::tr("Skeniram", "Scanning"), m_muxMiniLabel->text()));
        }
        if (auto m = QRegularExpression(R"((?:Signal=\s*|\()([0-9.]+)%)").match(line); m.hasMatch()) {
            double sig = m.captured(1).toDouble();
            m_scanSigBar->setValue(qMin(1000, int(sig * 10.0)));
            m_scanSigBar->setFormat(QString("%1 %2%").arg(QWaveLang::tr("Jačina", "Signal")).arg(sig, 0, 'f', 1));
        }
        if (auto m = QRegularExpression(R"(C/N=\s*([0-9.]+)dB)").match(line); m.hasMatch()) {
            double s = m.captured(1).toDouble();
            m_scanSnrBar->setValue(qMin(350, int(s * 10.0)));
            m_scanSnrBar->setFormat(QString("%1 %2 dB").arg(QWaveLang::tr("Kvalitet", "Quality")).arg(s, 0, 'f', 1));
            const char *col = (s < 14.0) ? "#e74c3c" : ((s < 18.5) ? "#e67e22" : "#2980b9");
            m_scanSnrBar->setStyleSheet(css + QString("QProgressBar::chunk { background: %1; border-radius: 3px; }").arg(col));
            if (s >= 11.5 && s_currentScanFreq > 0) s_detectedWeakFreqs.insert(s_currentScanFreq);
        }
        if (line.contains("Lock") && s_currentScanFreq > 0) s_detectedWeakFreqs.insert(s_currentScanFreq);

        if (auto m = QRegularExpression(R"(Service\s+(.+?),\s*provider\s*(.*))").match(line); m.hasMatch()) {
            m_foundLiveCount++;
            if (s_currentScanFreq > 0) s_foundFreqs.insert(s_currentScanFreq);
            QString srv = m.captured(1).trimmed();
            QString prov = m.captured(2).trimmed();

            if (!prov.isEmpty() && s_currentScanFreq > 0) {
                long mhz = s_currentScanFreq / 1000000;
                int ch = (mhz >= 474 && mhz <= 690) ? (21 + (mhz - 474) / 8) : 0;
                m_muxMiniLabel->setText(ch > 0 ? QString("MUX: Ch %1 (%2 MHz) • %3").arg(ch).arg(mhz).arg(prov)
                                               : QString("MUX: %1 MHz • %2").arg(mhz).arg(prov));
            }

            QRegularExpression freqPlaceholder(R"(^\d+\.\d+MHz#\d+$)");
            if (!freqPlaceholder.match(srv).hasMatch() && s_currentScanFreq > 0) {
                ChannelInfo liveCh{};
                liveCh.name = liveCh.zapName = srv;
                liveCh.provider = prov;
                liveCh.frequency = s_currentScanFreq;

                auto db = ChannelStorage::loadChannels();
                bool exists = false;
                for (auto &c : db) {
                    if (c.frequency == liveCh.frequency && c.name == liveCh.name) {
                        if (!prov.isEmpty()) c.provider = prov;
            exists = true;
                        break;
                    }
                }
                if (!exists) db.append(liveCh);
            ChannelStorage::saveChannels(db);

                QFile cf(ChannelStorage::dvbConfPath());
                QString existingConf;
                if (cf.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    existingConf = QString::fromUtf8(cf.readAll());
                    cf.close();
                }
                if (!existingConf.contains("[" + srv + "]") && cf.open(QIODevice::Append | QIODevice::Text)) {
                    QTextStream out(&cf);
                    out << "\n[" << srv << "]\n\tPROVIDER = " << prov
                    << "\n\tDELIVERY_SYSTEM = DVBT2\n\tFREQUENCY = " << s_currentScanFreq
                    << "\n\tBANDWIDTH_HZ = 8000000\n\tMODULATION = QAM/AUTO\n\tTRANSMISSION_MODE = AUTO\n";
                    cf.close();
                }
                emit channelsDatabaseUpdated();
            }

            QString pTxt = prov.isEmpty() ? "" : QString("  [Provider: %1]").arg(prov);
            m_scanLog->append(QString("  💾 [%1] %2%3").arg(m_foundLiveCount).arg(srv, pTxt));
            m_scanStatusLabel->setText(QString("%1: %2").arg(QWaveLang::tr("Automatski sačuvano uživo", "Live saved")).arg(m_foundLiveCount));
        }
    }
}
void SettingsDialog::onScanFinished(int, QProcess::ExitStatus) {
    if (!m_abortScan && !s_isRetryPass) {
        QList<long> missedFreqs;
        for (long hz : s_detectedWeakFreqs) {
            if (!s_foundFreqs.contains(hz)) missedFreqs.append(hz);
        }
        if (!missedFreqs.isEmpty()) {
            s_isRetryPass = true;
            m_totalMuxCount = missedFreqs.size();
            QFile rf("/tmp/qwave_retry_mux.txt");
            if (rf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
                QTextStream out(&rf);
                for (long hz : missedFreqs) {
                    out << "[CHANNEL]\n\tDELIVERY_SYSTEM = DVBT2\n\tFREQUENCY = " << hz
                    << "\n\tBANDWIDTH_HZ = 8000000\n\tMODULATION = QAM/AUTO\n\tTRANSMISSION_MODE = AUTO\n\n";
                }
                rf.close();
                m_scanLog->append(QWaveLang::tr("⚡ Otkriven slab signal — pokrećem produženi 2. prolaz (-T 9)...", "⚡ Weak signal detected — starting extended 2nd pass (-T 9)..."));
                QStringList args = {
                    "-oL", "-eL", "dvbv5-scan",
                    "-a", QString::number(selectedAdapter()),
            "-f", QString::number(selectedFrontend()),
            "-T", "9", "-N",
            "-o", "/tmp/qwave_scan_retry.conf", "/tmp/qwave_retry_mux.txt"
                };
                m_scanProcess->start("stdbuf", args);
                return;
            }
        }
    }

    m_scanRegionBtn->setEnabled(true);
    m_blindScanBtn->setEnabled(true);
    m_stopScanBtn->setEnabled(false);
    m_scanProgressBar->setValue(100);

    QList<ChannelInfo> scanned = ChannelStorage::parseDvbZapConf("/tmp/qwave_scan_out.conf");
    scanned.append(ChannelStorage::parseDvbZapConf("/tmp/qwave_scan_retry.conf"));

    auto readBlocks = [](const QString &path) {
        QMap<QString, QString> blocks;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return blocks;
            QString curKey, curTxt;
        while (!f.atEnd()) {
            QString line = QString::fromUtf8(f.readLine());
            QString tr = line.trimmed();
            if (tr.startsWith('[') && tr.endsWith(']')) {
                if (!curKey.isEmpty()) blocks[curKey] = curTxt;
            curKey = tr; curTxt = line;
            } else if (!curKey.isEmpty()) curTxt += line;
        }
        if (!curKey.isEmpty()) blocks[curKey] = curTxt;
            return blocks;
    };

    auto confBlocks = readBlocks(ChannelStorage::dvbConfPath());
    for (const QString &p : {"/tmp/qwave_scan_out.conf", "/tmp/qwave_scan_retry.conf"}) {
        auto newBlocks = readBlocks(p);
        for (auto it = newBlocks.cbegin(); it != newBlocks.cend(); ++it) confBlocks[it.key()] = it.value();
    }

    if (!confBlocks.isEmpty()) {
        QFile outConf(ChannelStorage::dvbConfPath());
        if (outConf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            QTextStream ts(&outConf);
            for (const auto &blk : confBlocks) ts << blk << "\n";
        }
    }

    QMap<QString, ChannelInfo> merged;
    for (const auto &c : ChannelStorage::loadChannels()) merged[QString("%1_%2").arg(c.frequency).arg(c.name)] = c;
            for (const auto &c : scanned) merged[QString("%1_%2").arg(c.frequency).arg(c.name)] = c;

            QList<ChannelInfo> finalList = merged.values();
    std::sort(finalList.begin(), finalList.end(), [](const ChannelInfo &a, const ChannelInfo &b) {
        if (a.frequency != b.frequency) return a.frequency < b.frequency;
        if (a.isScrambled != b.isScrambled) return !a.isScrambled;
        return a.serviceId < b.serviceId;
    });

    ChannelStorage::saveChannels(finalList);
    emit channelsDatabaseUpdated();

    if (finalList.isEmpty()) {
        m_muxMiniLabel->setText(QWaveLang::tr("MUX: Nema signala", "MUX: No signal"));
        m_scanStatusLabel->setText(QWaveLang::tr("Završeno — nema pronađenih kanala na izabranom opsegu.", "Finished — no channels found on selected range."));
        return;
    }

    m_scanLog->append(QWaveLang::tr("\n── Kompletna baza kanala uspešno sačuvana ──", "\n── Complete channel database saved ──"));
    for (const auto &c : finalList) {
        QString ico = c.isRadio ? "📻" : (c.isScrambled ? "🔒" : "📺");
        QString prov = c.provider.isEmpty() ? "" : QString(" [%1]").arg(c.provider);
        m_scanLog->append(QString("%1 %2%3 (%4 MHz)").arg(ico, c.name, prov).arg(c.frequency / 1000000));
    }
    m_scanStatusLabel->setText(QString("%1: %2").arg(QWaveLang::tr("Završeno i sačuvano! Ukupno u bazi", "Finished & saved! Total in database")).arg(finalList.size()));
}

void SettingsDialog::onClearDatabaseClicked() {
    ChannelStorage::saveChannels({});
    QFile::remove(ChannelStorage::dvbConfPath());
    m_scanProgressBar->setValue(0);
    m_muxMiniLabel->setText(QWaveLang::tr("MUX: Spreman", "MUX: Ready"));
    emit channelsDatabaseUpdated();
    m_scanStatusLabel->setText(QWaveLang::tr("Baza obrisana.", "Database cleared."));
}
