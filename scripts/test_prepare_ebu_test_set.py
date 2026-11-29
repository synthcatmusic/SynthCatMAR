import contextlib
import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import wave
from zipfile import ZipFile

import prepare_ebu_test_set as ebu


def wav_bytes():
    audio = io.BytesIO()
    with wave.open(audio, "wb") as wav:
        wav.setparams((2, 2, 48000, 0, "NONE", "not compressed"))
        wav.writeframes(bytes(4))
    return audio.getvalue()


class PrepareEbuTestSetTests(unittest.TestCase):
    def test_discovers_the_v5_zip_on_the_publication_page(self):
        html = """
        <a href="/archives/ebu-loudness-test-setv03.zip">Previous release</a>
        <a href="/archives/ebu-loudness-test-setv05.zip?download">Loudness test set <b>v5.0</b></a>
        """
        self.assertEqual(ebu.find_archive_url(ebu.PUBLICATION, html),
                         "https://tech.ebu.ch/archives/ebu-loudness-test-setv05.zip?download")

    def test_rejects_non_ebu_links_and_ambiguous_versions(self):
        other_host = '<a href="https://example.org/loudness-v05.zip">Download</a>'
        ambiguous = '<a href="/loudness-v05.zip">ZIP</a><a href="/loudness-v05-0.zip">ZIP</a>'
        with self.assertRaisesRegex(ValueError, "official EBU HTTPS URL"):
            ebu.find_archive_url(ebu.PUBLICATION, other_host)
        with self.assertRaisesRegex(ValueError, "expected one"):
            ebu.find_archive_url(ebu.PUBLICATION, ambiguous)

    def run_prepare(self, entries, allow_fixture_digest):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        root = Path(directory.name)
        archive = root / "test.zip"
        output = root / "output"
        with ZipFile(archive, "w") as zip_file:
            for name, data in entries:
                zip_file.writestr(name, data)
        sha = hashlib.sha256(archive.read_bytes()).hexdigest() if allow_fixture_digest else ebu.ARCHIVE_SHA256

        errors = io.StringIO()
        with (patch.object(ebu, "ARCHIVE_SHA256", sha),
              patch.object(sys, "argv", ["prepare", "--archive", str(archive), "--output", str(output)]),
              contextlib.redirect_stdout(io.StringIO()),
              contextlib.redirect_stderr(errors)):
            result = ebu.main()
        return result, output, errors.getvalue()

    def test_stages_only_wavs_and_discards_archive_paths(self):
        result, output, errors = self.run_prepare(
            [("../folder/seq-3341-1-24bit.wav", wav_bytes()), ("readme.txt", b"notes")], True)
        self.assertEqual(result, 0, errors)
        self.assertEqual([path.name for path in output.iterdir()], ["seq-3341-1-24bit.wav"])

    def test_checksum_mismatch_leaves_no_output(self):
        result, output, errors = self.run_prepare([("test.wav", wav_bytes())], False)
        self.assertEqual(result, 1)
        self.assertIn("checksum mismatch", errors)
        self.assertFalse(output.exists())

    def test_duplicate_basename_leaves_no_partial_output(self):
        result, output, errors = self.run_prepare(
            [("one/test.wav", wav_bytes()), ("two/test.WAV", wav_bytes())], True)
        self.assertEqual(result, 1)
        self.assertIn("duplicate WAV name", errors)
        self.assertFalse(output.exists())

    def test_corrupt_wav_leaves_no_partial_output(self):
        result, output, errors = self.run_prepare(
            [("good.wav", wav_bytes()), ("bad.wav", b"not audio file")], True)
        self.assertEqual(result, 1)
        self.assertIn("invalid WAV header", errors)
        self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
