#ifndef JITTERBUFFER_H
#define JITTERBUFFER_H

#include <cstdint>
#include <deque>

struct AudioFrame {
    uint16_t seq;
    uint8_t  data[1024];
    int      len;
};

class JitterBuffer
{
public:
    JitterBuffer();

    void setTargetDelay(int delayMs) { m_targetDelayMs = delayMs; }
    int  targetDelay() const { return m_targetDelayMs; }

    void push(uint16_t seq, const uint8_t* data, int len);
    bool pop(uint8_t* outData, int& outLen);

    float lossRate() const { return m_lossRate; }
    int   bufferedFrames() const { return (int)m_buffer.size(); }
    void  reset();

private:
    static const int MIN_DELAY_MS = 60;
    static const int MAX_DELAY_MS = 200;
    static const int FRAME_MS = 10;

    std::deque<AudioFrame> m_buffer;
    int m_targetDelayMs;
    uint16_t m_nextSeq;
    bool m_initialized;

    int m_totalPushed;
    int m_totalPopped;
    int m_totalLost;
    float m_lossRate;
    float m_avgLossRate;
};

#endif // JITTERBUFFER_H
