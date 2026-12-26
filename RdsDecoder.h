#pragma once
#include <QObject>
#include <QString>
#include <QByteArray>
#include <cstdint>

struct RdsData {
    QString piCode;
    QString psName;
    QString radioText;
    QString programType;
    bool isStereo = false;
};

class RdsDecoder : public QObject {
    Q_OBJECT
public:
    explicit RdsDecoder(QObject *parent = nullptr);

    void reset();
    void feedPcm171k(const QByteArray &pcmBytes);
    RdsData currentData() const { return m_data; }

signals:
    void rdsUpdated(const RdsData &data);

private:
    void processBit(int bit);
    void decodeGroup(uint16_t b0, uint16_t b1, uint16_t b2, uint16_t b3);
    static uint16_t calcSyndrome(uint32_t block26);

    RdsData m_data;
    double m_phase = 0.0;
    double m_iLp = 0.0, m_qLp = 0.0;
    double m_prevSym = 0.0;
    double m_bitTimer = 0.0;
    int m_lastRawBit = 0;

    uint32_t m_shiftReg = 0;
    int m_bitCount = 0;
    int m_blockIdx = 0;
    uint16_t m_blocks[4] = {0, 0, 0, 0};
    bool m_synced = false;

    char m_psBuf[9] = "        ";
    char m_rtBuf[65] = {0};
};
