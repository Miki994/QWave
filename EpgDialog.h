#pragma once
#include <QDialog>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QString>
#include "ChannelModel.h"

class EpgDialog : public QDialog {
    Q_OBJECT
public:
    explicit EpgDialog(QWidget *parent = nullptr);
    void setCurrentChannel(const ChannelInfo &ch, const QString &streamTitle);

private slots:
    void onRefreshClicked();

private:
    ChannelInfo m_channel;
    QString m_streamTitle;
    QLabel *m_headerLabel;
    QListWidget *m_epgList;
    QPushButton *m_refreshBtn;
};
