#include <cmath>
#include <vector>

#include "DSP/LoudnessMeter/IntegratedLoudnessGate.h"
#include "DSP/LoudnessMeter/LoudnessHistogram.h"
#include "SynthCatTest.h"

namespace
{
    using synthcat::dsp::IntegratedLoudnessGate;
    using synthcat::dsp::LoudnessHistogram;

    double energyFromLufs (double lufs)
    {
        return std::pow (10.0, (lufs - LoudnessHistogram::kLufsOffset) / 10.0);
    }

    double lufs (double power)
    {
        return LoudnessHistogram::kLufsOffset + 10.0 * std::log10 (power);
    }

    // Offline oracle. Retain every unquantised block and perform a full scan per reading.
    IntegratedLoudnessGate::Result reference (const std::vector<double>& energies)
    {
        long double sum = 0.0;
        for (auto energy : energies)
            sum += energy;

        const auto threshold = (sum / (long double) energies.size()) / 10.0L;
        IntegratedLoudnessGate::Result result;
        sum = 0.0;
        for (auto energy : energies)
        {
            if ((long double) energy > threshold)
            {
                ++result.blocks;
                sum += energy;
            }
        }
        if (result.blocks > 0)
            result.meanSquare = (double) (sum / (long double) result.blocks);
        return result;
    }

    class IntegratedLoudnessGateTests final : public synthcat::test::SynthCatTest
    {
    public:
        IntegratedLoudnessGateTests() : SynthCatTest ("Phase 3: integrated loudness gate precision") {}

        void runTest() override
        {
            testAdversarialGate();
            testOrderedAndRandomPrefixes();
            testTieAndHotSignal();
            testCapacityAndReset();
        }

    private:
        void check (const IntegratedLoudnessGate& gate, const std::vector<double>& energies)
        {
            const auto actual = gate.measure();
            const auto expected = reference (energies);
            expect (actual.exact);
            expectEquals (actual.blocks, expected.blocks);
            expectWithinAbsoluteError (lufs (actual.meanSquare), lufs (expected.meanSquare), 1.0e-10);
        }

        void testAdversarialGate()
        {
            begin ("Reproduce the original 19.59 LU gating error and compare the exact gate");
            const double quiet = -30.006;
            const double threshold = -30.0055;
            std::vector<double> energies (100, energyFromLufs (quiet));
            energies.push_back (101.0 * energyFromLufs (threshold + 10.0) - 100.0 * energies.front());

            IntegratedLoudnessGate gate;
            gate.prepare();
            LoudnessHistogram old;
            old.prepare();
            for (const auto energy : energies)
            {
                gate.add (energy);
                old.add (lufs (energy), energy);
            }
            expectEquals (old.gatedMean (10.0).blocks, uint64_t { 101 });
            expectWithinAbsoluteError (old.gatedMean (10.0).loudnessLufs - lufs (reference (energies).meanSquare),
                                       -19.590469, 1.0e-6);
            expectEquals (gate.measure().blocks, uint64_t { 1 });
            check (gate, energies);
        }

        void testOrderedAndRandomPrefixes()
        {
            begin ("Ordered, reversed and random insertions match the full-scan gate at each prefix");
            IntegratedLoudnessGate gate;
            gate.prepare();
            juce::Random random (730771);
            for (int order : { -1, 0, 1 })
            {
                gate.reset();
                std::vector<double> energies;
                for (int i = 0; i < 256; ++i)
                {
                    const auto level = order == 0 ? -69.9 + 86.0 * random.nextDouble()
                                                  : -27.0 + 0.16 * order * i;
                    energies.push_back (energyFromLufs (level));
                    gate.add (energies.back());
                    check (gate, energies);
                }
            }
        }

        void testTieAndHotSignal()
        {
            begin ("Exact relative gate ties are excluded; blocks above the former range stay valid");
            IntegratedLoudnessGate gate;
            gate.prepare();
            gate.add (1.0);
            gate.add (19.0);
            check (gate, { 1.0, 19.0 });
            expectEquals (gate.measure().blocks, uint64_t { 1 });

            gate.reset();
            gate.add (energyFromLufs (60.0));
            check (gate, { energyFromLufs (60.0) });
            expectWithinAbsoluteError (lufs (gate.measure().meanSquare), 60.0, 1.0e-12);
        }

        void testCapacityAndReset()
        {
            begin ("Fixed capacity retains duplicates, labels pooling and includes post-capacity energy");
            IntegratedLoudnessGate gate;
            gate.prepare (2);
            const auto storage = gate.getStorageBytes();
            const auto a = energyFromLufs (-20.0);
            const auto b = energyFromLufs (-21.0);
            const auto c = energyFromLufs (-22.0);
            gate.add (a);
            gate.add (b);
            gate.add (a);
            check (gate, { a, b, a });

            for (int i = 0; i < 10000; ++i)
                gate.add (c);
            const auto pooled = gate.measure();
            expect (! pooled.exact);
            expectEquals (pooled.blocks, uint64_t { 10003 });
            expectWithinAbsoluteError (pooled.meanSquare, (2.0 * a + b + 10000.0 * c) / 10003.0, 1.0e-13);
            expectEquals (gate.getStorageBytes(), storage);

            gate.reset();
            expectEquals (gate.measure().blocks, uint64_t { 0 });
            expect (gate.measure().exact);
            gate.add (c);
            check (gate, { c });
        }
    };

    static IntegratedLoudnessGateTests integratedLoudnessGateTests;
}
