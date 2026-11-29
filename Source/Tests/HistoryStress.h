#pragma once

#include "DSP/Metering/LoudnessHistory.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

namespace synthcat::test
{
    struct HistoryStressResult
    {
        int accepted = 0, rejected = 0, inconsistent = 0;
    };

    inline HistoryStressResult stressLoudnessHistory()
    {
        using dsp::LoudnessHistory;
        LoudnessHistory history;
        std::array<LoudnessHistory::Point, LoudnessHistory::kCapacity> points;
        std::atomic<bool> done { false };

        std::thread writer ([&]
        {
            for (int epoch = 0; epoch < 48; ++epoch)
            {
                history.clear();
                for (int i = 0; i < LoudnessHistory::kCapacity + 128; ++i)
                {
                    auto value = (float) (epoch * 10000 + i);
                    history.push (value, value + 0.25f, value + 0.5f);
                }
                // Provide coherent windows as well as deliberately contended periods.
                std::this_thread::sleep_for (std::chrono::microseconds (100));
            }
            done.store (true);
        });

        HistoryStressResult result;
        do
        {
            const int maxPoints = (result.accepted + result.rejected) % 2 == 0 ? (int) points.size() : 64;
            const int count = history.copyLatest (points.data(), maxPoints);
            if (count < 0)
            {
                ++result.rejected;
                continue;
            }
            ++result.accepted;
            for (int i = 0; i < count; ++i)
            {
                const auto& p = points[(std::size_t) i];
                const bool samePoint = std::abs (p.shortTerm - p.momentary - 0.25f) <= 0.0f
                                    && std::abs (p.truePeak - p.momentary - 0.5f) <= 0.0f;
                const bool contiguous = i == 0 || std::abs (p.momentary - points[(std::size_t) i - 1].momentary - 1.0f) <= 0.0f;
                if (! samePoint || ! contiguous)
                {
                    ++result.inconsistent;
                    break;
                }
            }
        }
        while (! done.load());
        writer.join();
        return result;
    }
}
