#pragma once
#include <QDialog>
#include <QComboBox>
#include <QPushButton>
#include <QCheckBox>
#include <QGroupBox>
#include <QLabel>
#include <QProgressBar>
#include <QTextEdit>
#include <QProcess>
#include <QJsonArray>
#include "ChannelModel.h"

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget *parent = nullptr);
    int selectedAdapter() const;
    int selectedFrontend() const;

signals:
    void channelsDatabaseUpdated();
    void singleChannelDetected(const ChannelInfo &info);
    void languageChanged();

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void refreshDevices();
    void loadRegionTables();
    void onCountryChanged(int index);
    void onLanguageChanged(int index);
    void onScanRegionClicked();
    void onBlindScanClicked();
    void onStopScanClicked();
    void onScanOutput();
    void onScanFinished(int exitCode, QProcess::ExitStatus status);
    void onClearDatabaseClicked();

private:
    void applyLanguage();
    QString createInitialMuxFile(const QString &mode);
    void startScanWithTable(const QString &tbl);

    QJsonArray m_euCountries;
    QGroupBox *m_langBox;
    QLabel *m_langLbl;
    QComboBox *m_langCombo;

    QGroupBox *m_hwBox;
    QComboBox *m_deviceCombo;
    QPushButton *m_refreshDevBtn;

    QGroupBox *m_scBox;
    QLabel *m_countryLbl;
    QComboBox *m_countryCombo;
    QLabel *m_muxLbl;
    QComboBox *m_regionCombo;
    QPushButton *m_refreshTablesBtn;
    QPushButton *m_scanRegionBtn;
    QPushButton *m_blindScanBtn;
    QCheckBox *m_includeVhfCheck;
    QPushButton *m_stopScanBtn;

    QLabel *m_muxMiniLabel;
    QProgressBar *m_scanSigBar;
    QProgressBar *m_scanSnrBar;
    QLabel *m_scanStatusLabel;
    QProgressBar *m_scanProgressBar;
    QTextEdit *m_scanLog;
    QLabel *m_dbLbl;
    QPushButton *m_clearDbBtn;
    QPushButton *m_closeBtn;

    QProcess *m_scanProcess;
    int m_totalMuxCount = 1;
    int m_foundLiveCount = 0;
    bool m_abortScan = false;
};
