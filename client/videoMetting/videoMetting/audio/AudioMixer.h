#ifndef AUDIOMIXER_H
#define AUDIOMIXER_H

#include <vector>
#include <cstdint>
#include <atomic>

class AudioMixer
{
public:
    AudioMixer(int frameSize = 480);

    int  addMember(uint32_t ssrc);
    void removeMember(int memberId);

    void writePCM(int memberId, const float* pcm, int numSamples);
    void mix(float* output, int numSamples);

    float maxVolume() const { return m_maxVolume.load(); }
    void  clear();

private:
    int m_frameSize;

    struct MemberBuffer {
        uint32_t ssrc;
        std::vector<float> pcm;
        bool active;
    };
    std::vector<MemberBuffer> m_members;
    std::atomic<float> m_maxVolume;
};

#endif // AUDIOMIXER_H
