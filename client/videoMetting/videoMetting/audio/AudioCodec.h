#ifndef AUDIOCODEC_H
#define AUDIOCODEC_H

#include <opus/opus.h>
#include <cstdint>
#include <atomic>

class AudioCodec
{
public:
    AudioCodec();
    ~AudioCodec();

    bool initEncoder(int sampleRate = 48000, int channels = 1);
    bool initDecoder(int sampleRate = 48000, int channels = 1);

    int encode(const float* pcm, int frameSize, uint8_t* output, int maxOutput);
    int decode(const uint8_t* data, int len, float* pcm, int frameSize);

    void setBitrate(int bitrate);
    void setFEC(bool enable);
    void updateBitrate(float lossRate);

    int getFrameSize() const { return m_frameSize; }

private:
    OpusEncoder* m_enc;
    OpusDecoder* m_dec;
    int m_sampleRate;
    int m_channels;
    int m_frameSize;
    int m_currentBitrate;
    std::atomic<bool> m_fecEnabled;
    int m_stableCount;    // FEC 切换滞后计数
    int m_desiredBitrate;
    bool m_desiredFEC;
};

#endif // AUDIOCODEC_H
