#include <cstdlib>
#include <functional>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>

#include "EbuCases.h"
#include "SynthCatTest.h"

/** Runs the EBU Tech 3341 / 3342 checks on the OFFICIAL EBU test files.

    The files are published by the EBU (https://tech.ebu.ch/loudness, "EBU loudness test set") and are not
    redistributed with this project. Point SYNTHCAT_EBU_TEST_DIR at the folder with the unzipped WAV files;
    without it the official-file test is reported as SKIPPED (never as passed).

    The harness itself is verified on every run: it writes our regenerated signals to a temporary folder using the
    official file-naming scheme, reads them back through the same WAV loader and evaluates them with the same code. */
namespace
{
    using namespace synthcat::test;

    struct Item
    {
        juce::String label;
        juce::String prefix;                                        // official files start with this
        std::function<std::vector<ebu::Check> (const ebu::Audio&)> verify;
    };

    std::vector<ebu::Check> single (const ebu::Check& c) { return { c }; }

    std::vector<Item> allItems()
    {
        std::vector<Item> items;
        for (int c : { 1, 2, 3, 4, 5, 9, 11, 12, 14 })
            items.push_back ({ "3341 case " + juce::String (c), "seq-3341-" + juce::String (c) + "-", [c] (const ebu::Audio& a) { return ebu::verify3341 (c, a); } });
        for (int i = 1; i <= 20; ++i)
        {
            items.push_back ({ "3341 case 10." + juce::String (i), "seq-3341-10-" + juce::String (i) + "-", [] (const ebu::Audio& a) { return ebu::verify3341Case10 (a); } });
            items.push_back ({ "3341 case 13." + juce::String (i), "seq-3341-13-" + juce::String (i) + "-", [] (const ebu::Audio& a) { return ebu::verify3341Case13 (a); } });
        }
        for (int c = 15; c <= 23; ++c)
            items.push_back ({ "3341 case " + juce::String (c), "seq-3341-" + juce::String (c) + "-", [c] (const ebu::Audio& a) { return single (ebu::verifyTruePeakCase (c, a)); } });
        for (int c = 1; c <= 4; ++c)
            items.push_back ({ "3342 case " + juce::String (c), "seq-3342-" + juce::String (c) + "-", [c] (const ebu::Audio& a) { return ebu::verify3342 (c, a); } });
        return items;
    }

    bool loadWav (const juce::File& file, ebu::Audio& out)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr || reader->numChannels != 2) return false;

        juce::AudioBuffer<float> buf (2, (int) reader->lengthInSamples);
        reader->read (&buf, 0, buf.getNumSamples(), 0, true, true);
        out.fs = reader->sampleRate;
        out.left.assign (buf.getReadPointer (0), buf.getReadPointer (0) + buf.getNumSamples());
        out.right.assign (buf.getReadPointer (1), buf.getReadPointer (1) + buf.getNumSamples());
        return true;
    }

    struct Outcome { int evaluated = 0, failed = 0; juce::StringArray missing, messages; };

    Outcome evaluateDirectory (const juce::File& dir)
    {
        Outcome o;
        const auto files = dir.findChildFiles (juce::File::findFiles, true, "*.wav");
        for (auto& item : allItems())
        {
            const juce::File* found = nullptr;
            for (auto& f : files)
                if (f.getFileName().startsWith (item.prefix)) { found = &f; break; }

            ebu::Audio audio;
            if (found == nullptr || ! loadWav (*found, audio))
            {
                o.missing.add (item.label + " (" + item.prefix + "*.wav)");
                continue;
            }
            ++o.evaluated;
            for (auto& c : item.verify (audio))
                if (! c.ok) { ++o.failed; o.messages.add (item.label + " " + c.what + ": " + c.detail); }
        }
        return o;
    }

    void writeWav (const juce::File& file, const ebu::Audio& a)
    {
        juce::WavAudioFormat wav;
        file.deleteFile();
        auto* stream = file.createOutputStream().release();
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream, a.fs, 2, 24, {}, 0));
        if (writer == nullptr) { delete stream; return; }
        juce::AudioBuffer<float> buf (2, a.size());
        for (int i = 0; i < a.size(); ++i) { buf.setSample (0, i, a.left[(size_t) i]); buf.setSample (1, i, a.right[(size_t) i]); }
        writer->writeFromAudioSampleBuffer (buf, 0, a.size());
    }
}

class EbuOfficialFilesTests final : public synthcat::test::SynthCatTest
{
public:
    EbuOfficialFilesTests() : SynthCatTest ("Phase 3: EBU official test files") {}

    void runTest() override
    {
        testHarnessWithRegeneratedFiles();
        testOfficialFiles();
    }

private:
    void testHarnessWithRegeneratedFiles()
    {
        begin ("Harness self-check: regenerated signals written as official-named 24-bit WAVs, read back and evaluated");
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("synthcat_ebu_selftest");
        dir.deleteRecursively();
        dir.createDirectory();

        for (int c : { 1, 2, 3, 4, 5, 9, 11, 12, 14 })
            writeWav (dir.getChildFile ("seq-3341-" + juce::String (c) + "-24bit.wav.wav"), ebu::generate3341 (c));
        for (int i = 0; i < 20; ++i)
        {
            writeWav (dir.getChildFile ("seq-3341-10-" + juce::String (i + 1) + "-24bit.wav.wav"), ebu::generate3341Case10 (i));
            writeWav (dir.getChildFile ("seq-3341-13-" + juce::String (i + 1) + "-24bit.wav.wav"), ebu::generate3341Case13 (i));
        }
        for (int c = 15; c <= 19; ++c)
            writeWav (dir.getChildFile ("seq-3341-" + juce::String (c) + "-24bit.wav.wav"), ebu::generateTruePeakCase (c));
        for (int c = 1; c <= 4; ++c)
            writeWav (dir.getChildFile ("seq-3342-" + juce::String (c) + "-16bit.wav"), ebu::generate3342 (c));

        const auto o = evaluateDirectory (dir);
        for (auto& m : o.messages) logMessage ("  FAIL " + m);
        expectEquals (o.failed, 0);
        expectEquals (o.evaluated, 9 + 40 + 5 + 4);
        expectEquals (o.missing.size(), 4);                          // cases 20-23 were not written in this self-check
        dir.deleteRecursively();
    }

    void testOfficialFiles()
    {
        const char* env = std::getenv ("SYNTHCAT_EBU_TEST_DIR");
        begin ("OFFICIAL EBU test files (Tech 3341 cases 1-5, 9-23, Tech 3342 cases 1-4)");
        if (env == nullptr || ! juce::File (juce::String (env)).isDirectory())
        {
            skip ("SYNTHCAT_EBU_TEST_DIR is not set; the official EBU files are not available in this run");
            return;
        }

        const auto o = evaluateDirectory (juce::File (juce::String (env)));
        for (auto& m : o.messages) logMessage ("  FAIL " + m);
        logMessage ("  evaluated " + juce::String (o.evaluated) + " official file(s)");
        expectEquals (o.failed, 0);
        expect (o.evaluated > 0, "no official file could be matched in " + juce::String (env));

        if (o.missing.size() > 0)
        {
            begin ("OFFICIAL EBU test files: cases that could not be found / loaded");
            skip (juce::String (o.missing.size()) + " case(s) not evaluated: " + o.missing.joinIntoString ("; "));
        }
    }
};

static EbuOfficialFilesTests ebuOfficialFilesTests;
