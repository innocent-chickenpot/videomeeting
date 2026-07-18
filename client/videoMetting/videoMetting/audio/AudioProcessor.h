#ifndef AUDIOPROCESSOR_H
#define AUDIOPROCESSOR_H

#include <webrtc_audio_processing/webrtc_audio_processing.h>

class AudioProcessor
{
public:
    AudioProcessor();
    ~AudioProcessor();

    bool init(int sampleRate = 48000, int channels = 1);
    void processStream(float* pcm_data, int numSamples);
    void processReverseStream(float* pcm_data, int numSamples);

private:
    webrtc::AudioProcessing* m_apm;
    webrtc::StreamConfig m_streamConfig;
    bool m_initialized;
};

#endif // AUDIOPROCESSOR_H
