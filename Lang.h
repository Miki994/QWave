#pragma once
#include <QString>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>

class QWaveLang {
public:
    static bool isEnglish() { return isEnglishRef() == 1; }

    static void setEnglish(bool en) {
        QFile f(settingsPath());
        QJsonObject obj;
        if (f.open(QIODevice::ReadOnly)) obj = QJsonDocument::fromJson(f.readAll()).object();
        obj["lang"] = en ? "en" : "sr";
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        isEnglishRef() = en ? 1 : 0;
    }

    static QString tr(const char *sr, const char *en) {
        return QString::fromUtf8(isEnglishRef() == 1 ? en : sr);
    }

private:
    static int &isEnglishRef() {
        static int val = -1;
        if (val == -1) {
            QFile f(settingsPath());
            val = (f.open(QIODevice::ReadOnly) &&
                   QJsonDocument::fromJson(f.readAll()).object().value("lang").toString("sr") == "en") ? 1 : 0;
        }
        return val;
    }
    static QString settingsPath() {
        QString dir = QDir::homePath() + "/.config/QWave";
        QDir().mkpath(dir);
        return dir + "/qwave_settings.json";
    }
};
