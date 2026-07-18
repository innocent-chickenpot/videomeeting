#ifndef AUDIOENGINE_H
#define AUDIOENGINE_H

#include <QObject>
#include <atomic>
#include <cstdint>
#include <map>
#include <opus/opus.h>
#include <portaudio.h>
#include "AudioProcessor.h"
#include "AudioCodec.h"
#include "AudioMixer.h"
#include "JitterBuffer.h"

class INetMediator;

// 远端成员音频状态
struct RemoteAudioMember {
    uint32_t ssrc;
    int      mixerId;
    OpusDecoder* decoder;
    JitterBuffer jitter;
};

class AudioEngine : public QObject
{
    Q_OBJECT

public:
    explicit AudioEngine(QObject* parent = nullptr);
    ~AudioEngine();

    bool init(int inDevice = -1, int outDevice = -1);
    void shutdown();

    void setRemoteAddr(const char* ip, uint16_t port);
    void setSSRC(uint32_t ssrc) { m_ssrc = ssrc; }
    uint32_t ssrc() const { return m_ssrc; }

    // 成员管理
    void addRemoteMember(uint32_t ssrc);
    void removeRemoteMember(uint32_t ssrc);
    void clearRemoteMembers();

    // 注入收到的 UDP 数据
    void onUdpReceived(const char* data, int len);

    // 控制
    void setMuted(bool muted);
    bool isMuted() const { return m_muted.load(); }
    float currentVolume() const { return m_currentVolume.load(); }
    std::atomic<float>* volumeAtomic() { return &m_currentVolume; }

    // 码率自适应
    void onRTCPFeedback(float lossRate, float jitterMs);

    // 设置网络发送接口
    void setUdpMediator(INetMediator* mediator) { m_udpMediator = mediator; }

signals:
    void SIG_audioError(QString msg);

private:
    static int paCallback(const void* input, void* output,
                          unsigned long frameCount,
                          const PaStreamCallbackTimeInfo* timeInfo,
                          PaStreamCallbackFlags statusFlags,
                          void* userData);

    int processAudio(const float* input, float* output, unsigned long frameCount);

private:
    PaStream* m_stream;
    AudioProcessor m_processor;
    AudioCodec m_codec;
    AudioMixer m_mixer;

    std::map<uint32_t, RemoteAudioMember> m_remoteMembers;

    INetMediator* m_udpMediator;
    uint32_t m_sfuIP;
    uint16_t m_sfuPort;

    std::atomic<bool> m_muted;
    std::atomic<float> m_currentVolume;
    std::atomic<bool> m_running;

    uint32_t m_ssrc;
    int m_sampleRate;
    int m_channels;
    int m_frameSize;

    uint16_t m_rtpSeq;
    uint32_t m_rtpTs;
};

#endif // AUDIOENGINE_H
