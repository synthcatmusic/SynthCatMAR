#include <cstdlib>
#include <functional>
#include <limits>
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
        juce::String filePattern;
        std::function<std::vector<ebu::Check> (const ebu::Audio&)> verify;

        bool matches (const juce::File& file) const
        {
            return file.getFileName().matchesWildcard (filePattern, true);
        }
    };

    std::vector<ebu::Check> single (const ebu::Check& c) { return { c }; }

    std::vector<Item> allItems()
    {
        std::vector<Item> items;
        for (int c : { 1, 2, 3, 4, 5, 9, 11, 12, 14 })
            items.push_back ({ "3341 case " + juce::String (c), "seq-3341-" + juce::String (c) + "-*.wav", [c] (const ebu::Audio& a) { return ebu::verify3341 (c, a); } });
        for (int i = 1; i <= 20; ++i)
        {
            items.push_back ({ "3341 case 10." + juce::String (i), "seq-3341-10-" + juce::String (i) + "-*.wav", [] (const ebu::Audio& a) { return ebu::verify3341Case10 (a); } });
            items.push_back ({ "3341 case 13." + juce::String (i), "seq-3341-13-" + juce::String (i) + "-*.wav", [] (const ebu::Audio& a) { return ebu::verify3341Case13 (a); } });
        }
        for (int c = 15; c <= 23; ++c)
            items.push_back ({ "3341 case " + juce::String (c), "seq-3341-" + juce::String (c) + "-*.wav", [c] (const ebu::Audio& a) { return single (ebu::verifyTruePeakCase (c, a)); } });
        for (int c = 1; c <= 4; ++c)
            items.push_back ({ "3342 case " + juce::String (c), "seq-3342-" + juce::String (c) + "-*.wav", [c] (const ebu::Audio& a) { return ebu::verify3342 (c, a); } });
        items.push_back ({ "3341 case 7 / 3342 case 5", "seq-3341-7_seq-3342-5-24bit.wav",
                           [] (const ebu::Audio& a) { return ebu::verifyOriginalProgramme (a, 5.0); } });
        items.push_back ({ "3341 case 8 / 3342 case 6", "seq-3341-2011-8_seq-3342-6-24bit-v02.wav",
                           [] (const ebu::Audio& a) { return ebu::verifyOriginalProgramme (a, 15.0); } });
        return items;
    }

    juce::String loadWav (const juce::File& file, ebu::Audio& out)
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.createInputStream().release(), true));
        if (reader == nullptr)
            return "cannot open a WAV reader";
        if (reader->numChannels != 2 || ! std::isfinite (reader->sampleRate) || reader->sampleRate <= 0)
            return "expected two channels and a positive finite sample rate";
        if (reader->lengthInSamples <= 0 || reader->lengthInSamples > std::numeric_limits<int>::max()
            || reader->bitsPerSample == 0
            || reader->lengthInSamples * 2 * reader->bitsPerSample / 8 > file.getSize())
            return "invalid PCM length or truncated file";

        juce::AudioBuffer<float> buf (2, (int) reader->lengthInSamples);
        if (! reader->read (&buf, 0, buf.getNumSamples(), 0, true, true))
            return "error decoding PCM";
        out.fs = reader->sampleRate;
        out.left.assign (buf.getReadPointer (0), buf.getReadPointer (0) + buf.getNumSamples());
        out.right.assign (buf.getReadPointer (1), buf.getReadPointer (1) + buf.getNumSamples());
        return {};
    }

    struct Outcome
    {
        int evaluated = 0, comparisons = 0, failed = 0;
        juce::StringArray missing, invalid, messages;
    };

    Outcome evaluateDirectory (const juce::File& dir)
    {
        Outcome o;
        const auto files = dir.findChildFiles (juce::File::findFiles, true, "*");
        for (const auto& item : allItems())
        {
            juce::Array<juce::File> matches;
            for (const auto& file : files)
                if (item.matches (file))
                    matches.add (file);

            if (matches.isEmpty())
            {
                o.missing.add (item.label + " (" + item.filePattern + ")");
                continue;
            }
            if (matches.size() > 1)
            {
                juce::StringArray paths;
                for (const auto& match : matches)
                    paths.add (match.getFullPathName());
                o.invalid.add (item.label + " matches multiple files: " + paths.joinIntoString ("; "));
                continue;
            }

            ebu::Audio audio;
            const auto& found = matches.getReference (0);
            if (const auto error = loadWav (found, audio); error.isNotEmpty())
            {
                o.invalid.add (item.label + ": " + found.getFullPathName() + ": " + error);
                continue;
            }
            ++o.evaluated;
            for (const auto& check : item.verify (audio))
            {
                ++o.comparisons;
                if (! check.ok)
                {
                    ++o.failed;
                    o.messages.add (item.label + " " + check.what + ": " + check.detail);
                }
            }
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
        testInvalidFixtures();
        testOfficialFiles();
    }

private:
    void testHarnessWithRegeneratedFiles()
    {
        begin ("Harness self-check: regenerated signals written as official-named 24-bit WAVs, read back and evaluated");
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("synthcat_ebu_" + juce::Uuid().toString());
        const juce::ScopeGuard cleanup { [&] { dir.deleteRecursively(); } };
        const auto created = dir.createDirectory();
        expect (created.wasOk(), created.getErrorMessage());
        if (created.failed())
            return;

        for (int c : { 1, 2, 3, 4, 5, 9, 11, 12, 14 })
            writeWav (dir.getChildFile ("seq-3341-" + juce::String (c) + "-24bit.wav.wav"), ebu::generate3341 (c));
        for (int i = 0; i < 20; ++i)
        {
            writeWav (dir.getChildFile ("seq-3341-10-" + juce::String (i + 1) + "-24bit.wav.wav"), ebu::generate3341Case10 (i));
            writeWav (dir.getChildFile ("seq-3341-13-" + juce::String (i + 1) + "-24bit.wav.wav"), ebu::generate3341Case13 (i));
        }
        for (int c = 15; c <= 19; ++c)
            writeWav (dir.getChildFile ("seq-3341-" + juce::String (c) + "-24bit.wav.wav"), ebu::generateTruePeakCase (c));
        for (int offset = 0; offset < 4; ++offset)
        {
            double referenceDb = 0.0;
            auto audio = ebu::generateTruePeakCase20to23 (offset, referenceDb);
            const auto gain = (float) std::pow (10.0, -referenceDb / 20.0);
            for (auto& sample : audio.left)  sample *= gain;
            for (auto& sample : audio.right) sample *= gain;
            writeWav (dir.getChildFile ("seq-3341-" + juce::String (20 + offset) + "-24bit.wav.wav"), audio);
        }
        for (int c = 1; c <= 4; ++c)
            writeWav (dir.getChildFile ("seq-3342-" + juce::String (c) + "-16bit.wav"), ebu::generate3342 (c));

        // These are synthetic, two-level surrogates for exercising the two programme assertions.
        auto fiveLu = ebu::makeAudio();
        ebu::appendTone (fiveLu, 20.0, -21.18);
        ebu::appendTone (fiveLu, 20.0, -26.18);
        writeWav (dir.getChildFile ("seq-3341-7_seq-3342-5-24bit.wav"), fiveLu);

        auto fifteenLu = ebu::makeAudio();
        ebu::appendTone (fifteenLu, 20.0, -23.0);
        ebu::appendTone (fifteenLu, 20.0, -38.0);
        writeWav (dir.getChildFile ("seq-3341-2011-8_seq-3342-6-24bit-v02.wav"), fifteenLu);

        const auto o = evaluateDirectory (dir);
        for (const auto& message : o.messages) logMessage ("  FAIL " + message);
        expectEquals (o.failed, 0);
        expectEquals (o.evaluated, 64);
        expectEquals (o.comparisons, 118);
        expect (o.invalid.isEmpty(), o.invalid.joinIntoString ("; "));
        expect (o.missing.isEmpty(), o.missing.joinIntoString ("; "));
    }

    void testInvalidFixtures()
    {
        begin ("Harness distinguishes missing, duplicate and unreadable WAVs");
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("synthcat_ebu_" + juce::Uuid().toString());
        const juce::ScopeGuard cleanup { [&] { dir.deleteRecursively(); } };
        const auto created = dir.createDirectory();
        expect (created.wasOk(), created.getErrorMessage());
        if (created.failed())
            return;

        expect (dir.getChildFile ("seq-3341-1-broken.wav").replaceWithText ("invalid WAV"));
        expect (dir.getChildFile ("seq-3341-2-duplicate-a.wav").replaceWithText ("invalid WAV"));
        expect (dir.getChildFile ("seq-3341-2-duplicate-b.WAV").replaceWithText ("invalid WAV"));
        const auto o = evaluateDirectory (dir);
        expectEquals (o.evaluated, 0);
        expectEquals (o.comparisons, 0);
        expectEquals (o.invalid.size(), 2);
        expect (o.invalid.joinIntoString ("; ").contains ("matches multiple files"));
        expect (o.invalid.joinIntoString ("; ").contains ("cannot open a WAV reader"));
        expectEquals (o.missing.size(), (int) allItems().size() - 2);
    }

    void testOfficialFiles()
    {
        const char* env = std::getenv ("SYNTHCAT_EBU_TEST_DIR");
        begin ("OFFICIAL EBU test files (Tech 3341 cases 1-5, 7-23, Tech 3342 cases 1-6)");
        if (env == nullptr)
        {
            skip ("SYNTHCAT_EBU_TEST_DIR is not set; the official EBU files are not available in this run",
                  SkipKind::MissingOfficialEbuFiles);
            return;
        }

        const auto dir = juce::File (juce::String (env));
        expect (dir.isDirectory(), "SYNTHCAT_EBU_TEST_DIR is not a directory: " + juce::String (env));
        if (! dir.isDirectory())
            return;

        const auto o = evaluateDirectory (dir);
        for (const auto& message : o.messages) logMessage ("  FAIL " + message);
        for (const auto& message : o.missing)  logMessage ("  MISSING " + message);
        for (const auto& message : o.invalid)  logMessage ("  INVALID " + message);
        logMessage ("  Official EBU: " + juce::String (o.evaluated) + "/" + juce::String ((int) allItems().size())
                    + " WAVs, " + juce::String (o.comparisons) + " comparisons, " + juce::String (o.failed)
                    + " numerical failures, " + juce::String (o.missing.size()) + " missing, "
                    + juce::String (o.invalid.size()) + " invalid");
        expectEquals (o.failed, 0);
        expectEquals (o.comparisons, 118, "the official set must exercise all comparisons");
        expect (o.missing.isEmpty(), o.missing.joinIntoString ("; "));
        expect (o.invalid.isEmpty(), o.invalid.joinIntoString ("; "));
    }
};

static EbuOfficialFilesTests ebuOfficialFilesTests;
