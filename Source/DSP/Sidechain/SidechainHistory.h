#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace synthcat::dsp
{
    // Audio-thread-only after prepare; one capture per chain segment, before
    // any in-place processing. Each reader chooses the preceding DSP latency.
    class SidechainHistory final
    {
    public:
        enum class Source { pre, external };
        struct Input { const float* left = nullptr; const float* right = nullptr; };
        struct Sample { float left = 0, right = 0; unsigned channels = 0; };
        static constexpr int maxChunk = 2048;
        static constexpr int maxDelay = 1048576;

        bool prepare (int delay, int chunk)
        {
            if (delay < 0 || delay > maxDelay || chunk <= 0 || chunk > maxChunk)
            {
                frames.clear(); delayLimit = chunkLimit = 0; reset(); return false;
            }
            frames.assign (static_cast<std::size_t> (delay + chunk), Frame{});
            delayLimit = delay; chunkLimit = chunk; reset(); return true;
        }

        void reset() noexcept { cursor = stored = segmentStart = segmentCount = 0; }

        bool capture (Input pre, Input external, int count) noexcept
        {
            segmentCount = 0;
            if (frames.empty() || count <= 0 || count > chunkLimit) { reset(); return false; }
            segmentStart = cursor;
            for (int i = 0; i < count; ++i)
            {
                frames[cursor] = { readInput (pre, i), readInput (external, i) };
                if (++cursor == frames.size()) cursor = 0;
            }
            stored = std::min (frames.size(), stored + static_cast<std::size_t> (count));
            segmentCount = static_cast<std::size_t> (count);
            return true;
        }

        Sample read (Source source, int delay, int offset) const noexcept
        {
            if (delay < 0 || delay > delayLimit || offset < 0
                || static_cast<std::size_t> (offset) >= segmentCount) return {};
            const auto back = segmentCount - static_cast<std::size_t> (offset)
                            + static_cast<std::size_t> (delay);
            if (back > stored) return {};
            const auto index = (segmentStart + frames.size() + static_cast<std::size_t> (offset)
                              - static_cast<std::size_t> (delay)) % frames.size();
            const auto& f = frames[index];
            switch (source)
            {
                case Source::pre: return f.pre;
                case Source::external: return f.external;
            }
            return {};
        }

    private:
        struct Frame { Sample pre, external; };
        static float finite (float x) noexcept { return std::isfinite (x) ? x : 0.0f; }
        static Sample readInput (Input input, int i) noexcept
        {
            if (!input.left) return {};
            const auto l = finite (input.left[i]);
            return { l, input.right ? finite (input.right[i]) : l, input.right ? 2u : 1u };
        }
        std::vector<Frame> frames;
        int delayLimit = 0, chunkLimit = 0;
        std::size_t cursor = 0, stored = 0, segmentStart = 0, segmentCount = 0;
    };
}
