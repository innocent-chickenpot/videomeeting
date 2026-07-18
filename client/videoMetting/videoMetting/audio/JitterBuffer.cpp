#include "JitterBuffer.h"
#include <algorithm>
#include <cstring>

JitterBuffer::JitterBuffer()
    : m_targetDelayMs(MIN_DELAY_MS)
    , m_nextSeq(0)
    , m_initialized(false)
    , m_totalPushed(0)
    , m_totalPopped(0)
    , m_totalLost(0)
    , m_lossRate(0.0f)
    , m_avgLossRate(0.0f)
{
}

void JitterBuffer::push(uint16_t seq, const uint8_t* data, int len)
{
    AudioFrame frame;
    frame.seq = seq;
    frame.len = len;
    if (len > 0 && data) {
        memcpy(frame.data, data, std::min(len, (int)sizeof(frame.data)));
    }

    m_totalPushed++;

    if (!m_initialized) {
        m_buffer.push_back(frame);
        m_nextSeq = seq + 1;
        m_initialized = true;
        return;
    }

    // 处理序号回绕: 距离超过 32768 认为回绕
    auto it = m_buffer.begin();
    for (; it != m_buffer.end(); ++it) {
        if (frame.seq == it->seq) return;  // 重复帧，丢弃

        uint16_t diff = frame.seq - it->seq;
        // 如果 diff > 32768，说明 frame.seq 回绕了（新包在旧包之前）
        if (diff < 32768) {
            // frame.seq 更新 (正常情况), 继续向后找位置
            if (frame.seq < it->seq) break;
        } else {
            // frame.seq 是回绕后的 (如 100 vs 65400), 插入此处
            break;
        }
    }
    m_buffer.insert(it, frame);

    // 统计丢包
    uint16_t expected = m_nextSeq;
    if (seq != expected) {
        uint16_t lost = seq - expected;
        m_totalLost += lost;
    }
    m_nextSeq = seq + 1;

    m_lossRate = (float)m_totalLost / (float)m_totalPushed;
    m_avgLossRate = m_avgLossRate * 0.9f + m_lossRate * 0.1f;

    // 自适应缓冲大小
    if (m_avgLossRate > 0.08f) {
        m_targetDelayMs = MAX_DELAY_MS;
    } else if (m_avgLossRate > 0.03f) {
        m_targetDelayMs = 100;
    } else {
        m_targetDelayMs = MIN_DELAY_MS;
    }
}

bool JitterBuffer::pop(uint8_t* outData, int& outLen)
{
    if (m_buffer.empty() || !m_initialized) {
        outLen = 0;
        return false;
    }

    int targetFrames = m_targetDelayMs / FRAME_MS;

    if ((int)m_buffer.size() < targetFrames) {
        outLen = 0;
        return false;
    }

    // 缓冲太满，跳帧加速
    if ((int)m_buffer.size() > MAX_DELAY_MS / FRAME_MS) {
        m_buffer.pop_front();
        m_totalPopped++;
    }

    AudioFrame& f = m_buffer.front();
    outLen = f.len;
    if (outLen > 0) {
        memcpy(outData, f.data, f.len);
    }
    m_buffer.pop_front();
    m_totalPopped++;
    return true;
}

void JitterBuffer::reset()
{
    m_buffer.clear();
    m_nextSeq = 0;
    m_initialized = false;
    m_totalPushed = 0;
    m_totalPopped = 0;
    m_totalLost = 0;
    m_lossRate = 0.0f;
    m_avgLossRate = 0.0f;
    m_targetDelayMs = MIN_DELAY_MS;
}
