#pragma once
#include <QMainWindow>
#include <QPushButton>
#include <QLabel>
#include <QProgressBar>
#include <QSlider>
#include <QDockWidget>
#include <QListWidget>
#include <QKeyEvent>
#include "MpvWidget.h"
#include "ChannelModel.h"

class SettingsDialog;
class EpgDialog;
class FmWindow;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void onStartClicked();
    void onStopClicked();
    void onRecClicked();
    void onEpgClicked();
    void onOpenFm();
    void onAboutClicked();
    void onOpenSettings();
    void onChannelDoubleClicked(QListWidgetItem *item);
    void reloadChannelList();
    void applyLanguage();

private:
    MpvWidget *m_mpvWidget;
    SettingsDialog *m_settingsDialog = nullptr;
    EpgDialog *m_epgDialog = nullptr;
    FmWindow *m_fmWindow = nullptr;

    QPushButton *m_startBtn;
    QPushButton *m_stopBtn;
    QPushButton *m_recBtn;
    QPushButton *m_epgBtn;
    QPushButton *m_fmBtn;
    QPushButton *m_aboutBtn;
    QPushButton *m_playlistToggleBtn;
    QPushButton *m_fullscreenBtn;
    QPushButton *m_settingsBtn;

    QLabel *m_nowPlayingLabel;
    QLabel *m_volLabel;
    QProgressBar *m_signalBar;
    QProgressBar *m_snrBar;
    QSlider *m_volumeSlider;

    QDockWidget *m_playlistDock;
    QListWidget *m_channelList;

    QList<ChannelInfo> m_channels;
    ChannelInfo m_activeChannel;
    QString m_currentStreamTitle;
};
