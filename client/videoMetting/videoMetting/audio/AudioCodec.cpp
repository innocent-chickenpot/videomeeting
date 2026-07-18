#include "AudioCodec.h"
#include <cstring>

AudioCodec::AudioCodec()
    : m_enc(nullptr)
    , m_dec(nullptr)
    , m_sampleRate(48000)
    , m_channels(1)
    , m_frameSize(480)
    , m_currentBitrate(32000)
    , m_fecEnabled(false)
    , m_stableCount(0)
    , m_desiredBitrate(32000)
    , m_desiredFEC(false)
{
}

AudioCodec::~AudioCodec()
{
    if (m_enc) { opus_encoder_destroy(m_enc); m_enc = nullptr; }
    if (m_dec) { opus_decoder_destroy(m_dec); m_dec = nullptr; }
}

bool AudioCodec::initEncoder(int sampleRate, int channels)
{
    m_sampleRate = sampleRate;
    m_channels = channels;
    m_frameSize = (sampleRate / 100);

    int err = 0;
    m_enc = opus_encoder_create(sampleRate, channels, OPUS_APPLICATION_VOIP, &err);
    if (err != OPUS_OK) return false;

    opus_encoder_ctl(m_enc, OPUS_SET_BITRATE(m_currentBitrate));
    opus_encoder_ctl(m_enc, OPUS_SET_COMPLEXITY(5));
    opus_encoder_ctl(m_enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    opus_encoder_ctl(m_enc, OPUS_SET_INBAND_FEC(0));
    opus_encoder_ctl(m_enc, OPUS_SET_DTX(1));
    return true;
}

bool AudioCodec::initDecoder(int sampleRate, int channels)
{
    m_sampleRate = sampleRate;
    m_channels = channels;
    m_frameSize = (sampleRate / 100);

    int err = 0;
    m_dec = opus_decoder_create(sampleRate, channels, &err);
    return (err == OPUS_OK);
}

int AudioCodec::encode(const float* pcm, int frameSize, uint8_t* output, int maxOutput)
{
    if (!m_enc) return -1;
    return opus_encode_float(m_enc, pcm, frameSize, output, maxOutput);
}

int AudioCodec::decode(const uint8_t* data, int len, float* pcm, int frameSize)
{
    if (!m_dec) return -1;

    if (data == nullptr || len <= 0) {
        return opus_decode_float(m_dec, nullptr, 0, pcm, frameSize, 1);
    }

    return opus_decode_float(m_dec, data, len, pcm, frameSize, 0);
}

void AudioCodec::setBitrate(int bitrate)
{
    if (!m_enc || m_currentBitrate == bitrate) return;
    m_currentBitrate = bitrate;
    opus_encoder_ctl(m_enc, OPUS_SET_BITRATE(bitrate));
}

void AudioCodec::setFEC(bool enable)
{
    if (!m_enc) return;
    m_fecEnabled.store(enable);
    m_desiredFEC = enable;      // 新增
    opus_encoder_ctl(m_enc, OPUS_SET_INBAND_FEC(enable ? 1 : 0));
}

void AudioCodec::updateBitrate(float lossRate)
{
    int newBitrate;
    bool newFEC;

    if (lossRate < 0.03f)      { newBitrate = 32000; newFEC = false; }
    else if (lossRate < 0.08f) { newBitrate = 20000; newFEC = true;  }
    else if (lossRate < 0.15f) { newBitrate = 12000; newFEC = true;  }
    else                       { newBitrate = 6000;  newFEC = true;  }

    // 滞后: 连续 3 次相同决策才切换
    if (newBitrate == m_desiredBitrate && newFEC == m_desiredFEC) {
        m_stableCount++;
    } else {
        m_desiredBitrate = newBitrate;
        m_desiredFEC = newFEC;
        m_stableCount = 1;
    }

    if (m_stableCount >= 3) {
        if (m_desiredBitrate != m_currentBitrate) {
            setBitrate(m_desiredBitrate);
        }
        if (m_desiredFEC != m_fecEnabled.load()) {
            setFEC(m_desiredFEC);
        }
        m_stableCount = 0;  // 防重复触发
    }
}
