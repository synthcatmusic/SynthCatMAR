#pragma once

#include "DSP/Chain/DelayLine.h"
#include "DSP/Chain/ProcessingModule.h"

/** Deterministic modules used only by the tests. They are NOT part of the plugin. */
namespace synthcat::test
{
    struct Counters
    {
        long samples  = 0;     // total samples handed to process()
        int  resets   = 0;
        int  prepares = 0;
    };

    class TestModuleBase : public dsp::ProcessingModule
    {
    public:
        explicit TestModuleBase (Counters* c) : counters (c) {}

        void prepare (double, int, int numChannels) override
        {
            if (counters != nullptr) ++counters->prepares;
            onPrepare (numChannels);
        }

        void reset() noexcept override
        {
            if (counters != nullptr) ++counters->resets;
            onReset();
        }

    protected:
        virtual void onPrepare (int) {}
        virtual void onReset() noexcept {}
        void count (int n) noexcept { if (counters != nullptr) counters->samples += n; }

        Counters* counters;
    };

    /** out = in * gain */
    class ScaleModule final : public TestModuleBase
    {
    public:
        explicit ScaleModule (float g, Counters* c = nullptr) : TestModuleBase (c), gain (g) {}

        void process (float* const* ch, int numChannels, int n) noexcept override
        {
            count (n);
            for (int c = 0; c < numChannels; ++c)
                juce::FloatVectorOperations::multiply (ch[c], gain, n);
        }

    private:
        float gain;
    };

    /** out = in + offset   (does not commute with ScaleModule, so order is audible) */
    class OffsetModule final : public TestModuleBase
    {
    public:
        explicit OffsetModule (float o, Counters* c = nullptr) : TestModuleBase (c), offset (o) {}

        void process (float* const* ch, int numChannels, int n) noexcept override
        {
            count (n);
            for (int c = 0; c < numChannels; ++c)
                juce::FloatVectorOperations::add (ch[c], offset, n);
        }

    private:
        float offset;
    };

    /** out[n] = gain * in[n - latency]; reports `latency` samples of latency. */
    class DelayScaleModule final : public TestModuleBase
    {
    public:
        DelayScaleModule (int latencySamples, float g, Counters* c = nullptr)
            : TestModuleBase (c), latency (latencySamples), gain (g) {}

        int getLatencySamples() const noexcept override { return latency; }

        void process (float* const* ch, int numChannels, int n) noexcept override
        {
            count (n);
            delay.process (ch, numChannels, n);
            for (int c = 0; c < numChannels; ++c)
                juce::FloatVectorOperations::multiply (ch[c], gain, n);
        }

    protected:
        void onPrepare (int numChannels) override { delay.prepare (numChannels, latency); }
        void onReset() noexcept override          { delay.reset(); }

    private:
        int latency;
        float gain;
        dsp::DelayLine delay;
    };
}
