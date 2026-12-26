#include "RdsDecoder.h"
#include <QMetaType>
#include <cmath>
#include <cstring>

static const uint16_t OFFSET_WORDS[4] = {0x0FC, 0x198, 0x168, 0x1B4};
static const char *PTY_NAMES[32] = {
    "None", "News", "Current Affairs", "Information", "Sport", "Education",
    "Drama", "Culture", "Science", "Varied", "Pop Music", "Rock Music",
    "Easy Listening", "Light Classical", "Serious Classical", "Other Music",
    "Weather", "Finance", "Children", "Social Affairs", "Religion", "Phone-In",
    "Travel", "Leisure", "Jazz Music", "Country Music", "National Music",
    "Oldies Music", "Folk Music", "Documentary", "Alarm Test", "Alarm"
};

RdsDecoder::RdsDecoder(QObject *parent) : QObject(parent) {
    qRegisterMetaType<RdsData>("RdsData");
    reset();
}

void RdsDecoder::reset() {
    m_data = RdsData();
    m_phase = m_iLp = m_qLp = m_prevSym = m_bitTimer = 0.0;
    m_lastRawBit = 0;
    m_shiftReg = 0;
    m_bitCount = m_blockIdx = 0;
    m_synced = false;
    std::memset(m_psBuf, ' ', 8);
    m_psBuf[8] = '\0';
    std::memset(m_rtBuf, 0, sizeof(m_rtBuf));
    emit rdsUpdated(m_data);
}

// Prima 228 kHz (4 * 57 kHz) WFM MPX odbirke (int16_t) iz kvadraturnog IQ demodulatora
void RdsDecoder::feedPcm171k(const QByteArray &pcmBytes) {
    const int16_t *samples = reinterpret_cast<const int16_t *>(pcmBytes.constData());
    int count = pcmBytes.size() / 2;
    const double fs = 228000.0;
    const double f57 = 57000.0;
    const double baseStep = 2.0 * M_PI * f57 / fs; // tačno pi/2 po odbirku!
    const double symPeriod = fs / 1187.5;          // tačno 192.0 odbirka po RDS bitu!

    static double hpState1 = 0.0, hpState2 = 0.0;
    static double freqTrim = 0.0;

    for (int i = 0; i < count; ++i) {
        double raw = samples[i] / 16384.0;

        // 1. Visokopropusni filter (~50 kHz) uklanja mono audio (0-15k) i stereo (23-53k)
        double hp1 = raw - hpState1;
        hpState1 += 0.78 * hp1;
        double hp2 = hp1 - hpState2;
        hpState2 += 0.78 * hp2;
        double x = hp2 * 4.0;

        // 2. Costas Loop (PLL) zaključava fazu 57 kHz BPSK RDS nosioca
        double iMix = x * std::cos(m_phase);
        double qMix = x * std::sin(m_phase);

        m_iLp += 0.02 * (iMix - m_iLp);
        m_qLp += 0.02 * (qMix - m_qLp);
        double err = (m_iLp >= 0.0 ? 1.0 : -1.0) * m_qLp;

        freqTrim = qBound(-0.003, freqTrim + 0.00001 * err, 0.003);
        m_phase += baseStep + freqTrim + 0.012 * err;
        if (m_phase >= 2.0 * M_PI) m_phase -= 2.0 * M_PI;
        if (m_phase < 0.0) m_phase += 2.0 * M_PI;

        // 3. Oporavak simbola na 1187.5 bps (192 odbirka po bitu)
        double sym = m_iLp;
        if ((sym >= 0.0 && m_prevSym < 0.0) || (sym < 0.0 && m_prevSym >= 0.0)) {
            double target = symPeriod * 0.5;
            m_bitTimer += 0.18 * (target - m_bitTimer);
        }
        m_prevSym = sym;

        m_bitTimer += 1.0;
        if (m_bitTimer >= symPeriod) {
            m_bitTimer -= symPeriod;
            int rawBit = (sym >= 0.0) ? 1 : 0;
            int diffBit = rawBit ^ m_lastRawBit;
            m_lastRawBit = rawBit;
            processBit(diffBit);
        }
    }
}

uint16_t RdsDecoder::calcSyndrome(uint32_t vec) {
    static const uint16_t parity[16] = {
        0x2DC, 0x16E, 0x0B7, 0x287, 0x39F, 0x313, 0x355, 0x376,
        0x1BB, 0x201, 0x3DC, 0x1EE, 0x0F7, 0x2A7, 0x38F, 0x31B
    };
    uint16_t reg = vec & 0x3FF;
    uint16_t data = (vec >> 10) & 0xFFFF;
    for (int i = 0; i < 16; ++i) {
        if (data & (1 << i)) reg ^= parity[i];
    }
    return reg;
}

void RdsDecoder::processBit(int bit) {
    m_shiftReg = ((m_shiftReg << 1) | (bit & 1)) & 0x03FFFFFF;
    m_bitCount++;

    if (!m_synced) {
        uint16_t syn = calcSyndrome(m_shiftReg);
        if (syn == OFFSET_WORDS[0]) {
            m_synced = true;
            m_blocks[0] = (m_shiftReg >> 10) & 0xFFFF;
            m_blockIdx = 1;
            m_bitCount = 0;
        }
        return;
    }

    if (m_bitCount == 26) {
        m_bitCount = 0;
        uint16_t syn = calcSyndrome(m_shiftReg);
        if (syn == OFFSET_WORDS[m_blockIdx]) {
            m_blocks[m_blockIdx] = (m_shiftReg >> 10) & 0xFFFF;
            m_blockIdx++;
            if (m_blockIdx == 4) {
                m_blockIdx = 0;
                decodeGroup(m_blocks[0], m_blocks[1], m_blocks[2], m_blocks[3]);
            }
        } else {
            m_synced = false;
            m_blockIdx = 0;
        }
    }
}

void RdsDecoder::decodeGroup(uint16_t b0, uint16_t b1, uint16_t b2, uint16_t b3) {
    bool changed = false;
    QString pi = QString("%1").arg(b0, 4, 16, QChar('0')).toUpper();
    if (pi != m_data.piCode) { m_data.piCode = pi; changed = true; }

    int pty = (b1 >> 5) & 0x1F;
    QString ptyStr = QString::fromLatin1(PTY_NAMES[pty]);
    if (ptyStr != m_data.programType) { m_data.programType = ptyStr; changed = true; }

    int groupType = (b1 >> 12) & 0x0F;
    bool versionB = (b1 >> 11) & 1;

    if (groupType == 0) {
        int seg = b1 & 0x03;
        char c1 = (b3 >> 8) & 0xFF;
        char c2 = b3 & 0xFF;
        if (c1 >= 32 && c1 <= 126) m_psBuf[seg * 2] = c1;
        if (c2 >= 32 && c2 <= 126) m_psBuf[seg * 2 + 1] = c2;
        QString ps = QString::fromLatin1(m_psBuf).trimmed();
        if (!ps.isEmpty() && ps != m_data.psName) { m_data.psName = ps; changed = true; }
    } else if (groupType == 2 && !versionB) {
        int seg = b1 & 0x0F;
        char chars[4] = {
            static_cast<char>((b2 >> 8) & 0xFF), static_cast<char>(b2 & 0xFF),
            static_cast<char>((b3 >> 8) & 0xFF), static_cast<char>(b3 & 0xFF)
        };
        for (int i = 0; i < 4; ++i) {
            if (chars[i] >= 32 && chars[i] <= 126) m_rtBuf[seg * 4 + i] = chars[i];
        }
        QString rt = QString::fromLatin1(m_rtBuf).trimmed();
        if (!rt.isEmpty() && rt != m_data.radioText) { m_data.radioText = rt; changed = true; }
    }

    if (changed) emit rdsUpdated(m_data);
}
