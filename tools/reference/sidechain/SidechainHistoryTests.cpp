#include "SidechainHistory.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <random>
#include <vector>

using H = synthcat::dsp::SidechainHistory;
using S = H::Sample;
static unsigned long long checks = 0;
static void eq (S actual, S expected)
{
    ++checks;
    assert (actual.left == expected.left && actual.right == expected.right && actual.channels == expected.channels);
}
int main()
{
    H h;
    eq (h.read (H::Source::pre, 0, 0), {});
    assert (!h.prepare (-1, 16));
    assert (!h.prepare (0, 0));
    assert (!h.prepare (H::maxDelay+1, 16));
    assert (!h.prepare (16, H::maxChunk+1));
    std::mt19937 rng (0x534d54);
    for (int maxDelay : {0, 1, 17, 112, 2376, 8192})
    for (int chunk : {1, 7, 64, 480, 2048})
    {
        assert (h.prepare (maxDelay, chunk));
        std::vector<S> pre, ext;
        std::vector<float> l (chunk), r (chunk), a (chunk), b (chunk);
        int t = 0;
        while (t < 22000)
        {
            const int n = std::min (22000-t, 1+static_cast<int>(rng()%static_cast<unsigned>(chunk)));
            const unsigned nc = 1u+rng()%2u, sc = rng()%3u;
            for (int i=0;i<n;++i)
            {
                l[i] = static_cast<float>(t+i+1); r[i] = -l[i];
                a[i] = 0.25f*l[i]; b[i] = -2.0f*a[i];
                pre.push_back ({l[i],nc==2?r[i]:l[i],nc});
                ext.push_back (sc ? S{a[i],sc==2?b[i]:a[i],sc} : S{});
            }
            assert (h.capture ({l.data(),nc==2?r.data():nullptr}, {sc?a.data():nullptr,sc==2?b.data():nullptr}, n));
            // Inputs may be overwritten by in-place processing immediately after capture.
            std::fill(l.begin(),l.end(),-999.f); std::fill(r.begin(),r.end(),-999.f);
            std::fill(a.begin(),a.end(),-999.f); std::fill(b.begin(),b.end(),-999.f);
            for (int i=0;i<n;++i)
            for (int d : {0,maxDelay/2,maxDelay,static_cast<int>(rng()%static_cast<unsigned>(maxDelay+1))})
            {
                const int ref=t+i-d;
                eq (h.read(H::Source::pre,d,i),ref<0?S{}:pre[static_cast<std::size_t>(ref)]);
                eq (h.read(H::Source::external,d,i),ref<0?S{}:ext[static_cast<std::size_t>(ref)]);
            }
            eq (h.read(H::Source::pre,-1,0),{});
            eq (h.read(H::Source::external,maxDelay+1,0),{});
            eq (h.read(H::Source::pre,0,n),{});
            t+=n;
        }
        h.reset(); eq(h.read(H::Source::pre,0,0),{});
        const float one=1.f;
        assert(h.capture({&one,nullptr},{},1));
        eq(h.read(H::Source::pre,0,0),{1.f,1.f,1});
        if(maxDelay>0)eq(h.read(H::Source::pre,maxDelay,0),{});
        assert(!h.capture({}, {}, chunk+1)); eq(h.read(H::Source::pre,0,0),{});
        assert(h.capture({&one,nullptr},{},1));
        if(maxDelay>0)eq(h.read(H::Source::pre,1,0),{});
        eq(h.read(static_cast<H::Source>(99),0,0),{});
    }
    assert(h.prepare(8,8));
    const float bad[]{std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN(),0.f};
    assert(h.capture({bad,nullptr},{bad,bad},3));
    for(int i=0;i<3;++i){eq(h.read(H::Source::pre,0,i),{0,0,1});eq(h.read(H::Source::external,0,i),{0,0,2});}
    std::cout << "PASS: " << checks << " sample comparisons\n";
}
