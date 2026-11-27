#pragma once

#include <algorithm>
#include <vector>
#include <juce_core/juce_core.h>

namespace synthcat::dsp
{
    /** Fixed integer delay, in place. All memory is allocated in prepare(). */
    class DelayLine
    {
    public:
        void prepare (int numChannels, int delaySamples)
        {
            delay = juce::jmax (0, delaySamples);
            buffers.assign ((size_t) juce::jmax (1, numChannels),
                            std::vector<float> ((size_t) juce::jmax (1, delay), 0.0f));
            pos = 0;
        }

        void reset() noexcept
        {
            for (auto& b : buffers)
                std::fill (b.begin(), b.end(), 0.0f);
            pos = 0;
        }

        int getDelay() const noexcept { return delay; }

        /** Replaces each sample with the one written `delay` samples earlier. */
        void process (float* const* channels, int numChannels, int numSamples) noexcept
        {
            if (delay <= 0)
                return;

            const int n = juce::jmin (numChannels, (int) buffers.size());
            int endPos = pos;

            for (int c = 0; c < n; ++c)
            {
                float* buf = buffers[(size_t) c].data();
                float* d   = channels[c];
                int p = pos;

                for (int i = 0; i < numSamples; ++i)
                {
                    const float in = d[i];
                    d[i] = buf[p];
                    buf[p] = in;
                    if (++p == delay)
                        p = 0;
                }
                endPos = p;
            }
            pos = endPos;
        }

    private:
        std::vector<std::vector<float>> buffers;
        int delay = 0;
        int pos = 0;
    };
}
