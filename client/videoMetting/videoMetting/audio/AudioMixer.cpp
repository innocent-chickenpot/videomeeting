#include "AudioMixer.h"
#include <algorithm>
#include <cmath>
#include <cstring>

AudioMixer::AudioMixer(int frameSize)
    : m_frameSize(frameSize)
    , m_maxVolume(0.0f)
{
}

int AudioMixer::addMember(uint32_t ssrc)
{
    for (size_t i = 0; i < m_members.size(); i++) {
        if (m_members[i].ssrc == ssrc) return (int)i;
    }

    MemberBuffer mb;
    mb.ssrc = ssrc;
    mb.pcm.resize(m_frameSize, 0.0f);
    mb.active = true;
    m_members.push_back(mb);
    return (int)(m_members.size() - 1);
}

void AudioMixer::removeMember(int memberId)
{
    if (memberId >= 0 && memberId < (int)m_members.size()) {
        m_members[memberId].active = false;
        m_members[memberId].pcm.assign(m_frameSize, 0.0f);
    }
}

void AudioMixer::writePCM(int memberId, const float* pcm, int numSamples)
{
    if (memberId < 0 || memberId >= (int)m_members.size()) return;

    auto& mb = m_members[memberId];
    mb.active = true;
    int copySize = std::min(numSamples, (int)mb.pcm.size());
    memcpy(mb.pcm.data(), pcm, copySize * sizeof(float));
}

void AudioMixer::mix(float* output, int numSamples)
{
    memset(output, 0, numSamples * sizeof(float));
    float maxVal = 0.0f;

    for (int i = 0; i < numSamples; i++) {
        float sum = 0.0f;
        for (size_t m = 0; m < m_members.size(); m++) {
            if (m_members[m].active) {
                sum += m_members[m].pcm[i];
            }
        }
        if (sum > 1.0f)  sum = 1.0f;
        if (sum < -1.0f) sum = -1.0f;
        output[i] = sum;

        float absVal = std::fabs(sum);
        if (absVal > maxVal) maxVal = absVal;
    }

    m_maxVolume.store(maxVal);
}

void AudioMixer::clear()
{
    m_members.clear();
    m_maxVolume.store(0.0f);
}
