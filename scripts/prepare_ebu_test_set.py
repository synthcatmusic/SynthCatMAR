"""Download and stage the EBU's v5 loudness test WAVs for local validation or CI."""

import argparse
import hashlib
from html.parser import HTMLParser
from pathlib import Path, PurePosixPath
import re
import shutil
import sys
import tempfile
from urllib.error import HTTPError
from urllib.parse import unquote, urljoin, urlparse
from urllib.request import HTTPRedirectHandler, Request, build_opener
from zipfile import BadZipFile, ZipFile

PUBLICATION = "https://tech.ebu.ch/publications/ebu_loudness_test_set"
ARCHIVE_URL = "https://tech.ebu.ch/files/live/sites/tech/files/shared/testmaterial/ebu-loudness-test-setv05.zip"
ARCHIVE_SHA256 = "9cc500b4df83f7c21855c74dce795ef5209a752bf884253ae57d0ce512efb062"
MAX_BYTES = 2 * 1024**3


def require_ebu_url(url):
    parsed = urlparse(url)
    host = parsed.hostname or ""
    if parsed.scheme != "https" or not (host == "ebu.ch" or host.endswith(".ebu.ch")):
        raise ValueError(f"expected an official EBU HTTPS URL, got {url}")
    return url


class EbuRedirects(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        require_ebu_url(newurl)
        return super().redirect_request(req, fp, code, msg, headers, newurl)


class PublicationLinks(HTMLParser):
    def __init__(self):
        super().__init__()
        self.links = []
        self.href = None
        self.label = []

    def handle_starttag(self, tag, attrs):
        if tag == "a":
            self.href = dict(attrs).get("href")
            self.label = []

    def handle_data(self, data):
        if self.href is not None:
            self.label.append(data)

    def handle_endtag(self, tag):
        if tag == "a" and self.href is not None:
            self.links.append((self.href, "".join(self.label)))
            self.href = None


def find_archive_url(page_url, html):
    parser = PublicationLinks()
    parser.feed(html)
    candidates = set()
    for href, label in parser.links:
        url = urljoin(page_url, href)
        path = unquote(urlparse(url).path).lower()
        if path.endswith(".zip") and "loudness" in f"{path} {label.lower()}" and re.search(
            r"(?:v(?:ersion)?[ ._-]*)0?5(?:[._-]0)?(?:[^0-9]|$)",
            f"{path} {label.lower()}",
        ):
            candidates.add(require_ebu_url(url))
    if len(candidates) != 1:
        raise ValueError(f"expected one v5 loudness ZIP link on {page_url}, found {sorted(candidates)}")
    return candidates.pop()


def download_archive(destination):
    opener = build_opener(EbuRedirects())

    def fetch(url):
        print(f"GET {url}", flush=True)
        return opener.open(Request(require_ebu_url(url), headers={"User-Agent": "SynthCat-EBU-validation/1"}), timeout=60)

    # The publication page and its linked ZIP are distinct resources. Use the
    # official direct link first; the SHA-256 gate below remains mandatory.
    # Do not retry an access denial or use an unofficial mirror.
    try:
        response = fetch(ARCHIVE_URL)
    except HTTPError as error:
        if error.code not in (404, 410):
            raise
        error.close()
        with fetch(PUBLICATION) as publication:
            page = publication.read(2 * 1024**2 + 1)
            if len(page) > 2 * 1024**2:
                raise ValueError("EBU publication exceeds the expected HTML size")
            archive_url = find_archive_url(publication.geturl(), page.decode(publication.headers.get_content_charset() or "utf-8"))
        response = fetch(archive_url)

    with response, destination.open("wb") as archive:
        print(f"EBU archive response: HTTP {response.status}, {response.geturl()}", flush=True)
        downloaded = 0
        while chunk := response.read(1024**2):
            downloaded += len(chunk)
            if downloaded > MAX_BYTES:
                raise ValueError(f"EBU ZIP exceeds {MAX_BYTES} bytes")
            archive.write(chunk)


def stage_wavs(archive, staging):
    names = set()
    total_bytes = 0
    with ZipFile(archive) as zip_file:
        for entry in zip_file.infolist():
            # Use only the basename. Archive paths and file modes never reach the filesystem.
            name = PurePosixPath(entry.filename.replace("\\", "/")).name
            if entry.is_dir() or name.startswith("._") or not name.lower().endswith(".wav"):
                continue
            if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 ._()\-]*", name):
                raise ValueError(f"unsupported WAV filename in archive: {name!r}")
            if name.lower() in names:
                raise ValueError(f"duplicate WAV name in archive: {name}")
            names.add(name.lower())
            total_bytes += entry.file_size
            if total_bytes > MAX_BYTES or entry.file_size < 12:
                raise ValueError(f"invalid archive WAV size: {name} ({entry.file_size} bytes)")
            with zip_file.open(entry) as source, (staging / name).open("xb") as target:
                header = source.read(12)
                if header[:4] not in (b"RIFF", b"RF64") or header[8:] != b"WAVE":
                    raise ValueError(f"invalid WAV header: {name}")
                target.write(header)
                shutil.copyfileobj(source, target)
    if not names:
        raise ValueError("archive contains no WAV files")
    return len(names)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True, help="new directory for extracted WAVs")
    parser.add_argument("--archive", type=Path, help="local v5 ZIP already obtained from the EBU")
    args = parser.parse_args()
    output = args.output.absolute()

    try:
        if output.exists() or output.is_symlink():
            raise ValueError(f"output already exists: {output}")
        output.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="synthcat-ebu-", dir=output.parent) as temp:
            workspace = Path(temp)
            archive = args.archive
            if archive is None:
                archive = workspace / "ebu-v5.zip"
                download_archive(archive)
            with archive.open("rb") as source:
                digest = hashlib.file_digest(source, "sha256").hexdigest()
            print(f"EBU ZIP SHA-256: {digest}", flush=True)
            if digest != ARCHIVE_SHA256:
                raise ValueError(f"EBU v5 ZIP checksum mismatch, expected {ARCHIVE_SHA256}")
            staging = workspace / "wavs"
            staging.mkdir()
            count = stage_wavs(archive, staging)
            staging.rename(output)
            print(f"Staged {count} WAV files at {output}", flush=True)
    except (OSError, ValueError, RuntimeError, BadZipFile) as error:
        print(f"EBU test set preparation failed ({type(error).__name__}): {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
