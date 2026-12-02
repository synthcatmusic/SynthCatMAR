import contextlib
import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch
from urllib.error import HTTPError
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

    @staticmethod
    def response(data, url):
        response = io.BytesIO(data)
        response.status = 200
        response.geturl = lambda: url
        response.headers = Mock()
        response.headers.get_content_charset.return_value = "utf-8"
        return response

    def test_direct_official_archive_does_not_require_publication_page(self):
        with tempfile.TemporaryDirectory() as temp:
            destination = Path(temp) / "test.zip"
            opener = Mock()
            opener.open.return_value = self.response(b"zip", ebu.ARCHIVE_URL)
            with patch.object(ebu, "build_opener", return_value=opener):
                ebu.download_archive(destination)
            self.assertEqual(destination.read_bytes(), b"zip")
            self.assertEqual(opener.open.call_count, 1)
            self.assertEqual(opener.open.call_args.args[0].full_url, ebu.ARCHIVE_URL)

    def test_direct_archive_404_discovers_replacement_on_official_page(self):
        with tempfile.TemporaryDirectory() as temp:
            destination = Path(temp) / "test.zip"
            replacement = "https://tech.ebu.ch/new/loudness-v05.zip"
            opener = Mock()
            opener.open.side_effect = [
                HTTPError(ebu.ARCHIVE_URL, 404, "not found", {}, None),
                self.response(f'<a href="{replacement}">ZIP</a>'.encode(), ebu.PUBLICATION),
                self.response(b"zip", replacement),
            ]
            with patch.object(ebu, "build_opener", return_value=opener):
                ebu.download_archive(destination)
            self.assertEqual(destination.read_bytes(), b"zip")
            self.assertEqual([call.args[0].full_url for call in opener.open.call_args_list],
                             [ebu.ARCHIVE_URL, ebu.PUBLICATION, replacement])

    def test_direct_archive_403_stops_without_retry_or_output(self):
        with tempfile.TemporaryDirectory() as temp:
            destination = Path(temp) / "test.zip"
            opener = Mock()
            opener.open.side_effect = HTTPError(ebu.ARCHIVE_URL, 403, "forbidden", {}, None)
            with patch.object(ebu, "build_opener", return_value=opener):
                with self.assertRaises(HTTPError):
                    ebu.download_archive(destination)
            self.assertFalse(destination.exists())
            self.assertEqual(opener.open.call_count, 1)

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
