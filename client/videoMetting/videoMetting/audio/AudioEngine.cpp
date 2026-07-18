#include "AudioEngine.h"
#include "INetMediator.h"
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <portaudio.h>

// Windows Socket 头 (用于 inet_addr, htons, htonl, ntohl)
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#endif

AudioEngine::AudioEngine(QObject* parent)
    : QObject(parent)
    , m_stream(nullptr)
    , m_mixer(480)
    , m_udpMediator(nullptr)
    , m_sfuIP(0)
    , m_sfuPort(0)
    , m_muted(false)
    , m_currentVolume(0.0f)
    , m_running(false)
    , m_ssrc(0)
    , m_sampleRate(48000)
    , m_channels(1)
    , m_frameSize(480)
    , m_rtpSeq(0)
    , m_rtpTs(0)
{
}

AudioEngine::~AudioEngine()
{
    shutdown();
}

bool AudioEngine::init(int inDevice, int outDevice)
{
    PaError err = Pa_Initialize();
    if (err != paNoError) {
        Q_EMIT SIG_audioError(QString("PortAudio init failed: %1").arg(Pa_GetErrorText(err)));
        return false;
    }

    if (!m_processor.init(m_sampleRate, m_channels)) {
        Q_EMIT SIG_audioError("WebRTC AudioProcessing init failed");
        return false;
    }

    if (!m_codec.initEncoder(m_sampleRate, m_channels)) {
        Q_EMIT SIG_audioError("Opus encoder init failed");
        return false;
    }
    if (!m_codec.initDecoder(m_sampleRate, m_channels)) {
        Q_EMIT SIG_audioError("Opus decoder init failed");
        return false;
    }

    // 生成随机 SSRC
    srand((unsigned int)time(nullptr));
    m_ssrc = (uint32_t)(rand() ^ (rand() << 15));

    // 打开 PortAudio 流
    PaStreamParameters inParam;
    inParam.device = inDevice < 0 ? Pa_GetDefaultInputDevice() : inDevice;
    inParam.channelCount = m_channels;
    inParam.sampleFormat = paFloat32;
    inParam.suggestedLatency = Pa_GetDeviceInfo(inParam.device)->defaultLowInputLatency;
    inParam.hostApiSpecificStreamInfo = nullptr;

    PaStreamParameters outParam;
    outParam.device = outDevice < 0 ? Pa_GetDefaultOutputDevice() : outDevice;
    outParam.channelCount = m_channels;
    outParam.sampleFormat = paFloat32;
    outParam.suggestedLatency = Pa_GetDeviceInfo(outParam.device)->defaultLowOutputLatency;
    outParam.hostApiSpecificStreamInfo = nullptr;

    err = Pa_OpenStream(&m_stream,
        &inParam, &outParam,
        m_sampleRate, m_frameSize,
        paNoFlag,
        paCallback, this);

    if (err != paNoError) {
        Q_EMIT SIG_audioError(QString("PortAudio open stream failed: %1").arg(Pa_GetErrorText(err)));
        return false;
    }

    m_running.store(true);
    err = Pa_StartStream(m_stream);
    if (err != paNoError) {
        Q_EMIT SIG_audioError(QString("PortAudio start stream failed: %1").arg(Pa_GetErrorText(err)));
        return false;
    }

    return true;
}

void AudioEngine::shutdown()
{
    m_running.store(false);

    if (m_stream) {
        Pa_StopStream(m_stream);
        Pa_CloseStream(m_stream);
        m_stream = nullptr;
    }
    Pa_Terminate();
}

void AudioEngine::setRemoteAddr(const char* ip, uint16_t port)
{
    m_sfuIP = inet_addr(ip);
    m_sfuPort = port;
}

void AudioEngine::addRemoteMember(uint32_t ssrc)
{
    if (m_remoteMembers.find(ssrc) != m_remoteMembers.end()) return;

    RemoteAudioMember member;
    member.ssrc = ssrc;

    int err = 0;
    member.decoder = opus_decoder_create(m_sampleRate, m_channels, &err);
    if (err != OPUS_OK) return;

    member.mixerId = m_mixer.addMember(ssrc);
    m_remoteMembers[ssrc] = member;
}

void AudioEngine::removeRemoteMember(uint32_t ssrc)
{
    auto it = m_remoteMembers.find(ssrc);
    if (it == m_remoteMembers.end()) return;

    m_mixer.removeMember(it->second.mixerId);
    opus_decoder_destroy(it->second.decoder);
    m_remoteMembers.erase(it);
}

void AudioEngine::clearRemoteMembers()
{
    for (auto& pair : m_remoteMembers) {
        opus_decoder_destroy(pair.second.decoder);
    }
    m_remoteMembers.clear();
    m_mixer.clear();
}

void AudioEngine::setMuted(bool muted)
{
    m_muted.store(muted);
}

void AudioEngine::onUdpReceived(const char* data, int len)
{
    if (!m_running.load()) return;
    if (len < 12) return;

    // 解析 RTP 固定头
    uint32_t recv_ssrc = 0;
    uint16_t seq = 0;
    memcpy(&recv_ssrc, data + 8, 4);
    recv_ssrc = ntohl(recv_ssrc);
    memcpy(&seq, data + 2, 2);
    seq = ntohs(seq);

    auto it = m_remoteMembers.find(recv_ssrc);
    if (it == m_remoteMembers.end()) return;

    // 提取 Opus payload (跳过 12 字节 RTP 头)
    const uint8_t* opusData = (const uint8_t*)(data + 12);
    int opusLen = len - 12;

    it->second.jitter.push(seq, opusData, opusLen);
}

void AudioEngine::onRTCPFeedback(float lossRate, float jitterMs)
{
    Q_UNUSED(jitterMs);
    m_codec.updateBitrate(lossRate);
}

// ===== PortAudio 回调 =====

int AudioEngine::paCallback(const void* input, void* output,
                            unsigned long frameCount,
                            const PaStreamCallbackTimeInfo* timeInfo,
                            PaStreamCallbackFlags statusFlags,
                            void* userData)
{
    AudioEngine* self = (AudioEngine*)userData;
    return self->processAudio((const float*)input, (float*)output, frameCount);
}

int AudioEngine::processAudio(const float* input, float* output, unsigned long frameCount)
{
    int frames = (int)frameCount;

    // ==== 接收链路: JitterBuffer → 解码 → 混音 ====
    for (auto& pair : m_remoteMembers) {
        uint8_t opusBuf[1024] = {0};
        int opusLen = 0;
        if (pair.second.jitter.pop(opusBuf, opusLen) && opusLen > 0) {
            float pcmOut[480];
            int decoded = opus_decode_float(pair.second.decoder,
                opusBuf, opusLen, pcmOut, frames, 0);
            if (decoded > 0) {
                m_mixer.writePCM(pair.second.mixerId, pcmOut, decoded);
            }
        } else {
            // 丢帧 → Opus PLC
            float pcmOut[480];
            int decoded = opus_decode_float(pair.second.decoder,
                nullptr, 0, pcmOut, frames, 1);
            if (decoded > 0) {
                m_mixer.writePCM(pair.second.mixerId, pcmOut, decoded);
            }
        }
    }

    // ==== 混音 → 扬声器 ====
    float mixedForSpeaker[480];
    m_mixer.mix(mixedForSpeaker, frames);
    memcpy(output, mixedForSpeaker, frames * sizeof(float));

    // ==== 发送链路: 采集 → 3A → Opus → UDP ====
    if (input && !m_muted.load()) {
        float micBuf[480];
        memcpy(micBuf, input, frames * sizeof(float));

        // 喂远端参考 (扬声器将要播放的 → 用于 AEC)
        m_processor.processReverseStream(mixedForSpeaker, frames);
        // 3A 处理近端麦克风
        m_processor.processStream(micBuf, frames);

        // Opus 编码
        uint8_t encoded[1024];
        int encLen = m_codec.encode(micBuf, frames, encoded, sizeof(encoded));

        if (encLen > 0 && m_udpMediator && m_sfuPort > 0) {
            // 手动构造 RTP 头 + 发送
            uint8_t rtpPacket[1500];
            rtpPacket[0] = 0x80;  // V=2, P=0, X=0, CC=0
            rtpPacket[1] = 0x60;  // M=0, PT=96 (dynamic for Opus)

            uint16_t netSeq = htons(m_rtpSeq++);
            memcpy(rtpPacket + 2, &netSeq, 2);

            uint32_t netTs = htonl(m_rtpTs);
            memcpy(rtpPacket + 4, &netTs, 4);
            m_rtpTs += frames;

            uint32_t netSSRC = htonl(m_ssrc);
            memcpy(rtpPacket + 8, &netSSRC, 4);

            memcpy(rtpPacket + 12, encoded, encLen);

            m_udpMediator->SendTo(m_sfuIP, m_sfuPort, (char*)rtpPacket, 12 + encLen);
        }

        // 更新当前音量
        float maxVal = 0.0f;
        for (int i = 0; i < frames; i++) {
            float absVal = std::fabs(micBuf[i]);
            if (absVal > maxVal) maxVal = absVal;
        }
        m_currentVolume.store(maxVal);
    } else {
        m_currentVolume.store(0.0f);
    }

    return paContinue;
}
