#include "AudioProcessor.h"
#include <cstring>

AudioProcessor::AudioProcessor()
    : m_apm(nullptr)
    , m_initialized(false)
{
}

AudioProcessor::~AudioProcessor()
{
    if (m_apm) {
        delete m_apm;
        m_apm = nullptr;
    }
}

bool AudioProcessor::init(int sampleRate, int channels)
{
    if (m_initialized) return true;

    m_apm = webrtc::AudioProcessing::Create();
    if (!m_apm) return false;

    webrtc::ProcessingConfig proc_config({
        webrtc::StreamConfig(sampleRate, channels),  // input stream
        webrtc::StreamConfig(sampleRate, channels),  // output stream
        webrtc::StreamConfig(sampleRate, channels),  // reverse input
        webrtc::StreamConfig(sampleRate, channels)   // reverse output
    });

    int err = m_apm->Initialize(proc_config);
    if (err != 0) return false;

    m_apm->echo_cancellation()->Enable(true);
    m_apm->echo_cancellation()->set_suppression_level(
        webrtc::EchoCancellation::kHighSuppression);

    m_apm->gain_control()->Enable(true);
    m_apm->gain_control()->set_mode(webrtc::GainControl::kAdaptiveAnalog);
    m_apm->gain_control()->set_target_level_dbfs(3);

    m_apm->noise_suppression()->Enable(true);
    m_apm->noise_suppression()->set_level(webrtc::NoiseSuppression::kHigh);

    m_apm->high_pass_filter()->Enable(true);
    m_apm->voice_detection()->Enable(true);

    m_streamConfig = webrtc::StreamConfig(sampleRate, channels);
    m_initialized = true;
    return true;
}

void AudioProcessor::processStream(float* pcm_data, int numSamples)
{
    if (!m_initialized) return;

    webrtc::AudioFrame frame;
    frame.sample_rate_hz_ = m_streamConfig.sample_rate_hz();
    frame.num_channels_ = m_streamConfig.num_channels();
    frame.samples_per_channel_ = numSamples / m_streamConfig.num_channels();

    size_t dataSize = numSamples * sizeof(float);
    memcpy(frame.mutable_data(), pcm_data, dataSize);

    m_apm->ProcessStream(&frame);

    memcpy(pcm_data, frame.data(), dataSize);
}

void AudioProcessor::processReverseStream(float* pcm_data, int numSamples)
{
    if (!m_initialized) return;

    webrtc::AudioFrame frame;
    frame.sample_rate_hz_ = m_streamConfig.sample_rate_hz();
    frame.num_channels_ = m_streamConfig.num_channels();
    frame.samples_per_channel_ = numSamples / m_streamConfig.num_channels();

    size_t dataSize = numSamples * sizeof(float);
    memcpy(frame.mutable_data(), pcm_data, dataSize);

    m_apm->ProcessReverseStream(&frame);
}
