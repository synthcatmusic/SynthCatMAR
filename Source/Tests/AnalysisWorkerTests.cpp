#include "../DSP/Analysis/AnalysisWorker.h"
#include <memory>

namespace
{
    template <class Check>
    void runWorkerChecks (Check check)
    {
        using namespace synthcat::dsp;
        auto assembler = std::make_unique<AnalysisAssembler>();
        auto& a = *assembler;
        check (a.prepare (48000), "prepare assembler");
        auto storage = std::make_unique<AnalysisFrame>();
        auto& frame = *storage;
        int publications = 0;
        auto publish = [&](const AnalysisFrame& f) { frame = f; ++publications; };
        auto push = [&](std::uint64_t pos)
        {
            const float x = static_cast<float> (0.5 * std::sin (2.0 * SpectrumAnalysis::pi * static_cast<double> (pos%16)/16.0));
            a.push ({ pos, x, x, x*0.5f, -x*0.5f }, 0, publish);
        };
        for (std::uint64_t i = 0; i < 4095; ++i) push (i);
        check (publications == 0, "no partial frame");
        push (4095);
        check (publications == 1 && frame.valid && frame.endPosition == 4096, "first frame");
        check (std::abs (frame.spectrum[0][256]+6.0206f) < 0.001f, "pre spectrum");
        check (std::abs (frame.spectrum[3][256]+12.0412f) < 0.001f, "post spectrum");
        check (frame.preStereo.correlationValid && frame.preStereo.correlation > 0.999, "pre correlation");
        check (frame.postStereo.correlationValid && frame.postStereo.correlation < -0.999, "post correlation");
        check (frame.preScope.count == 1024 && frame.postScope.count == 1024, "bounded consecutive scope points");
        check (std::abs (frame.preScope.points[4].mid-0.5f) < 1e-6f && std::abs (frame.preScope.points[4].side) < 1e-6f, "mono scope vertical");
        check (std::abs (frame.postScope.points[4].mid) < 1e-6f && std::abs (frame.postScope.points[4].side+0.25f) < 1e-6f, "antiphase scope horizontal");
        for (std::uint64_t i = 4096; i < 6144; ++i) push (i);
        check (publications == 2 && frame.endPosition == 6144, "50 percent overlap");
        push (7000);
        check (publications == 3 && !frame.valid, "gap invalidates prior window");
        for (std::uint64_t i = 7001; i < 11095; ++i) push (i);
        check (publications == 3, "no frame across gap");
        push (11095);
        check (publications == 4 && frame.valid && frame.endPosition == 11096, "fresh contiguous frame");

        auto ownedWorker = std::make_unique<AnalysisWorker>();
        auto& worker = *ownedWorker;
        check (worker.prepare (48000), "start worker");
        std::array<float, 4096> x {};
        x.fill (0.5f);
        worker.begin (x.data(), nullptr, 4096);
        worker.finish (x.data(), nullptr, 4096);
        const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds (5);
        bool received = false;
        while (std::chrono::steady_clock::now() < deadline)
        {
            worker.readSnapshot (frame);
            if (frame.valid) { received = true; break; }
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
        check (received && frame.endPosition == 4096 && std::abs (frame.spectrum[0][0]+6.0206f) < 0.001f, "worker delivers calibrated frame");
        worker.stop(); worker.readSnapshot (frame);
        check (!frame.valid, "stop invalidates snapshot");
        check (!worker.prepare (0), "invalid rate rejected");
        check (worker.prepare (96000), "restart at new rate");
        worker.readSnapshot (frame);
        check (!frame.valid, "restart does not expose old frame");
        worker.stop();

        for (const auto size : { 1024u, 2048u, 4096u, 8192u, 16384u, 32768u })
        {
            check (a.configure (size, false), "configure supported size");
            const int before = publications;
            for (std::uint32_t i = 0; i < size; ++i) push (i);
            check (publications == before+1 && frame.valid && frame.length == size, "exact frame length");
            check (std::abs (frame.spectrum[0][size/16]+6.0206f) < 0.001f, "calibration at selected size");
            const auto hop = size >= 8192u ? size/4u : size/2u;
            for (std::uint32_t i = size; i < size+hop-1; ++i) push (i);
            check (publications == before+1, "No premature overlapped frame");
            push (size+hop-1);
            check (publications == before+2 && frame.endPosition == size+hop, "Adaptive overlap publication cadence");
            check (std::abs (frame.spectrum[0][size/16]+6.0206f) < 0.001f, "Overlapped frame remains calibrated");
        }
        check (!a.configure (3000, false), "reject invalid size");
        check (a.configure (1024, true), "configure power smoothing");
        auto dc = [&](std::uint64_t pos, float level) { a.push ({ pos, level, level, level, level }, 0, publish); };
        for (std::uint64_t i = 0; i < 1024; ++i) dc (i, 1.0f);
        check (frame.smoothed && std::abs (frame.spectrum[0][0]) < 0.001f, "first frame initializes average");
        for (std::uint64_t i = 1024; i < 2048; ++i) dc (i, 0.0f);
        const double alpha = std::exp (-512.0/(48000.0*0.15));
        const double half = 0.5-1.0/1024.0; // periodic Hann sum for first half
        const double expected = 10.0*std::log10 (alpha*(alpha+(1-alpha)*half*half));
        check (std::abs (frame.spectrum[0][0]-expected) < 0.002, "power-domain exponential average");
        check(std::abs(a.rawPostSpectrum()[0][0]-20.*std::log10(half))<.002,
              "shared raw POST excludes accumulated spectrum smoothing");
        check (std::abs (frame.peak[0][0]) < 0.001f, "raw peak retained across quiet frames");
        a.resetPeaks();
        for (std::uint64_t i = 2048; i < 2560; ++i) dc (i, 0.0f);
        check (frame.peak[0][0] < -159.0f, "peak reset clears previous maximum");
        dc (5000, 0.0f);
        for (std::uint64_t i = 5001; i < 6024; ++i) dc (i, 0.0f);
        check (frame.valid && frame.spectrum[0][0] < -159.0f && frame.peak[0][0] < -159.0f, "gap clears average and peaks");
        check (a.configure (8192, true), "Large FFT power smoothing");
        const int beforeLarge = publications;
        for (std::uint64_t i = 0; i < 8192; ++i) dc (i, 1.0f);
        for (std::uint64_t i = 8192; i < 10240; ++i) dc (i, 0.0f);
        double remainingWeight = 0;
        for (unsigned i = 0; i < 6144; ++i)
            remainingWeight += .5-.5*std::cos (2*SpectrumAnalysis::pi*i/8192.);
        const double amplitude = remainingWeight/4096.;
        const double largeAlpha = std::exp (-2048./(48000.*.15));
        const double largeExpected = 10*std::log10 (largeAlpha+(1-largeAlpha)*amplitude*amplitude);
        check (publications == beforeLarge+2 && frame.endPosition == 10240, "75 percent overlap with smoothing");
        check (std::abs (frame.spectrum[0][0]-largeExpected)<.002, "150 ms averaging uses actual large-window hop");
        check (!worker.requestConfiguration (3000, true), "worker rejects invalid size");
        check (worker.requestConfiguration (1024, true) && worker.prepare (48000), "worker uses requested settings");
        worker.begin (x.data(), nullptr, 1024); worker.finish (x.data(), nullptr, 1024);
        auto until = std::chrono::steady_clock::now()+std::chrono::seconds (5);
        do { worker.readSnapshot (frame); if (frame.valid) break; std::this_thread::sleep_for (std::chrono::milliseconds (2)); }
        while (std::chrono::steady_clock::now() < until);
        check (frame.valid && frame.length == 1024 && frame.smoothed, "worker publishes selected configuration");
        check (worker.requestConfiguration (2048, false), "change configuration while running");
        worker.begin (x.data(), nullptr, 4096); worker.finish (x.data(), nullptr, 4096);
        until = std::chrono::steady_clock::now()+std::chrono::seconds (5);
        do { worker.readSnapshot (frame); if (frame.valid && frame.length == 2048) break; std::this_thread::sleep_for (std::chrono::milliseconds (2)); }
        while (std::chrono::steady_clock::now() < until);
        check (frame.valid && frame.length == 2048 && !frame.smoothed, "worker publishes new size without restart");
        check (!worker.requestConfiguration (2048, false, static_cast<AnalysisWindow> (4)), "worker rejects invalid window");
        check (worker.requestConfiguration (2048, false, AnalysisWindow::BlackmanHarris), "change window without restart");
        worker.begin (x.data(), nullptr, 4096); worker.finish (x.data(), nullptr, 4096);
        until = std::chrono::steady_clock::now()+std::chrono::seconds (5);
        do { worker.readSnapshot (frame); if (frame.valid && frame.window == AnalysisWindow::BlackmanHarris) break; std::this_thread::sleep_for (std::chrono::milliseconds (2)); }
        while (std::chrono::steady_clock::now() < until);
        check (frame.valid && frame.window == AnalysisWindow::BlackmanHarris && frame.length == 2048, "window selection reaches snapshot");
        check (std::abs (frame.spectrum[0][0]+6.0206f) < 0.001f, "window change preserves DC calibration");
        worker.stop();

        // No editor or GUI snapshot consumption is required for sharing.
        auto remote=std::make_unique<AnalysisWorker>();
        check(worker.requestConfiguration(1024,false)&&worker.prepare(48000),"instance local prepare");
        check(remote->requestConfiguration(1024,false)&&remote->prepare(48000),"instance remote prepare");
        check(!worker.instanceSharingRequested()&&!remote->instanceSharingRequested(),"sharing is opt-in");
        worker.requestInstanceSharing(true);remote->requestInstanceSharing(true);
        const auto waitFor=[](auto predicate){
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
            do {if(predicate())return true;std::this_thread::sleep_for(std::chrono::milliseconds(2));}
            while(std::chrono::steady_clock::now()<deadline);return false;
        };
        check(waitFor([&]{return worker.instanceIdentity()!=0&&remote->instanceIdentity()!=0;}),"register two workers");
        check(worker.instanceIdentity()!=remote->instanceIdentity(),"distinct live IDs");
        const auto feed=[&](bool offline){
            for(unsigned i=0;i<1024;++i)x[i]=float(.5*std::sin(2.*SpectrumAnalysis::pi*i/16.));
            // Multiple complete windows permit asynchronous tag observation.
            for(int j=0;j<4;++j){worker.begin(x.data(),nullptr,1024,offline);worker.finish(x.data(),nullptr,1024);}
        };
        const auto freshPeer=[&]{
            const auto peers=remote->readInstancePeers();
            for(unsigned i=0;i<peers.count;++i)
                if(peers.entries[i].id==worker.instanceIdentity()&&peers.entries[i].fresh)return true;
            return false;
        };
        feed(false);
        check(waitFor(freshPeer),"closed-editor worker publishes a fresh spectrum");
        {
            const auto peers=remote->readInstancePeers();bool calibrated=false;
            for(unsigned i=0;i<peers.count;++i)if(peers.entries[i].id==worker.instanceIdentity()&&peers.entries[i].fresh){
                const auto& s=peers.entries[i].spectrum;
                calibrated=s.sampleRate==48000.&&s.fftSize==1024&&std::abs(*std::max_element(s.db.begin(),s.db.end())+6.0206f)<.2f;
            }
            check(calibrated,"shared POST spectrum retains sine calibration");
        }
        feed(true);check(waitFor([&]{return !freshPeer();}),"offline invalidates previous spectrum");
        check(!freshPeer(),"no offline spectrum");
        feed(false);check(waitFor(freshPeer),"online resume publishes only new frames");
        const auto oldId=worker.instanceIdentity();
        check(worker.requestInstanceGroup(19),"switch sharing group");
        check(waitFor([&]{return worker.instanceIdentity()!=0&&worker.instanceIdentity()!=oldId&&
            worker.readInstanceGroup().member&&worker.readInstanceGroup().group==19;}),"new group has distinct identity");
        check(worker.readInstancePeers().count==0&&remote->readInstancePeers().count==0,"different groups do not discover one another");
        check(!worker.readInstanceGroup().local.fresh,"new group has no previous spectrum");
        check(remote->requestInstanceGroup(19),"remote joins same explicit group");
        check(waitFor([&]{return remote->readInstancePeers().count==1;}),"same group discovers worker");
        feed(false);check(waitFor(freshPeer),"new group receives fresh eligible windows");
        worker.requestInstanceSharing(false);
        check(waitFor([&]{return worker.instanceIdentity()==0&&remote->readInstancePeers().count==0;}),"disable retires registration");
        worker.stop();remote->stop();
    }
}

#ifdef SYNTHCAT_WORKER_STANDALONE
#include <iostream>
int main()
{
    int checks = 0, failures = 0;
    runWorkerChecks ([&](bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::cerr << message << '\n'; } });
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
#else
#include "SynthCatTest.h"
class AnalysisWorkerTests final : public synthcat::test::SynthCatTest
{
public:
    AnalysisWorkerTests() : SynthCatTest ("Phase 4: analysis worker") {}
    void runTest() override
    {
        begin ("Contiguous overlapping FFT frames and worker lifecycle");
        runWorkerChecks ([this](bool ok, const char* message) { expect (ok, message); });
    }
};
static AnalysisWorkerTests analysisWorkerTests;
#endif
