#!/usr/bin/env python3
"""Stop secrets, personal data and unpinned dependencies from being committed.

  python scripts/check_repo.py                    check everything in the git index
  python scripts/check_repo.py --strip FILE.jpg   remove location and camera data from a JPEG

Runs before each commit (.githooks/pre-commit) and in CI. Standard library only.
To accept a line that is a false alarm, put "check-repo: allow" on it.
"""
import re
import struct
import subprocess
import sys
from pathlib import Path

ALLOW = "check-repo: allow"
REQUIRED = ["README.md", "LICENSE", "CHANGELOG.md", "CONTRIBUTING.md", "SECURITY.md", "THIRD_PARTY.md",
            ".gitignore", ".gitattributes", ".editorconfig"]
BAD_NAME = re.compile(r"(^|/)(\.env(\..+)?|secrets?\.(h|hpp|ini|json|toml|ya?ml)|credentials\.json|id_(rsa|ed25519)"
                      r"|.+\.(pem|p12|pfx|key|heic))$", re.I)
OK_NAME = re.compile(r"\.(example|sample|template)(\.|$)", re.I)
SECRET = [
    ("private key", re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY-----")),
    ("access token", re.compile(r"\b(gh[pousr]_\w{30,}|github_pat_\w{30,}|sk-[A-Za-z0-9_-]{24,}|AKIA[0-9A-Z]{16}"
                                r"|AIza[\w-]{35}|xox[abprs]-[\w-]{10,})")),
    ("Wi-Fi password", re.compile(r"WiFi\.begin\(\s*\"[^\"]+\"\s*,\s*\"[^\"]+\"", re.I)),
    ("hard-coded secret", re.compile(r"\b\w*(?:pass|api_?key|secret|psk)\w*(?:\[\w*\])?\s*=\s*"
                                     r"[\"'][^\"'\s<>{}%$]{8,}[\"']", re.I)),
]
USER_DIR = re.compile(r"(?:\b[A-Z]:(?:\\\\|\\|/)+Users(?:\\\\|\\|/)+|(?<![\w.])/(?:home|Users)/)([A-Za-z0-9_-]+)", re.I)
FAKE_USERS = {"me", "you", "user", "username", "name", "jo", "runner", "public", "example"}
EMAIL = re.compile(r"\b[\w.+-]+@([\w-]+(?:\.[\w-]+)*\.(?:com|net|org|edu|me|io|dev|gov))\b", re.I)
FAKE_MAIL = re.compile(r"(^|\.)(example\.(com|net|org)|noreply\.github\.com|anthropic\.com)$", re.I)


def git(*args, data=None):
    return subprocess.run(["git", *args], input=data, capture_output=True, check=True).stdout


def index():
    """Yield (path, content) for every file as it would be committed."""
    entries = [e.split("\t", 1) for e in git("ls-files", "-s", "-z").decode("utf-8", "replace").split("\0") if e]
    entries = [(meta.split()[1], path) for meta, path in entries if not meta.startswith("160000")]
    out, pos = git("cat-file", "--batch", data="".join(f"{sha}\n" for sha, _ in entries).encode()), 0
    for _, path in entries:
        end = out.index(b"\n", pos)
        size = int(out[pos:end].split()[2])
        yield path, out[end + 1:end + 1 + size]
        pos = end + size + 2


def exif_tags(blob):
    """Tag -> raw 4-byte value for the main EXIF directory of a JPEG, PNG or WebP."""
    for marker, skip in ((b"Exif\0\0", 6), (b"eXIf", 4), (b"EXIF", 8)):
        at = blob.find(marker)
        tiff = blob[at + skip:] if at >= 0 else b""
        if tiff[:4] in (b"II*\0", b"MM\0*"):
            order = "<" if tiff[:2] == b"II" else ">"
            start = struct.unpack_from(order + "I", tiff, 4)[0]
            if start + 2 > len(tiff):
                return {}, order
            count = struct.unpack_from(order + "H", tiff, start)[0]
            rows = (tiff[start + 2 + i * 12:start + 14 + i * 12] for i in range(count))
            return {struct.unpack(order + "H", r[:2])[0]: r[8:12] for r in rows if len(r) == 12}, order
    return {}, "<"


def strip_jpeg(path):
    """Drop EXIF, XMP and comments without re-encoding. Keeps only the rotation flag."""
    blob = Path(path).read_bytes()
    if blob[:2] != b"\xff\xd8":
        sys.exit(f"{path} is not a JPEG")
    tags, order = exif_tags(blob)
    turn = struct.unpack(order + "H", tags[0x112][:2])[0] if 0x112 in tags else 1
    out, pos = bytearray(b"\xff\xd8"), 2
    if turn != 1:
        tiff = b"II*\0" + struct.pack("<IHHHIHHI", 8, 1, 0x112, 3, 1, turn, 0, 0)
        out += b"\xff\xe1" + struct.pack(">H", len(tiff) + 8) + b"Exif\0\0" + tiff
    while blob[pos] == 0xFF and blob[pos + 1] != 0xDA:
        size = struct.unpack_from(">H", blob, pos + 2)[0] + 2
        if blob[pos + 1] not in (0xE1, 0xED, 0xFE):
            out += blob[pos:pos + size]
        pos += size
    Path(path).write_bytes(bytes(out) + blob[pos:])
    print(f"{path}: metadata removed")


def check_text(path, text):
    for n, line in enumerate(text.splitlines(), 1):
        if ALLOW in line or len(line) > 5000:
            continue
        for label, pattern in SECRET:
            if pattern.search(line):
                yield f"{path}:{n}: possible {label}"
        if any(m[1].lower() not in FAKE_USERS for m in USER_DIR.finditer(line)):
            yield f"{path}:{n}: path that names a computer user"
        if any(not FAKE_MAIL.search(m[1]) for m in EMAIL.finditer(line)):
            yield f"{path}:{n}: email address"


def check_pins(path, text):
    """Every platform and library in platformio.ini must name one exact version."""
    key = ""
    for n, raw in enumerate(text.splitlines(), 1):
        line = re.split(r"(?:^|\s);", raw)[0].rstrip()
        if not line.strip():
            continue
        if not line[0].isspace():
            key, _, line = line.partition("=")
            key = key.strip()
        value = line.strip()
        if key not in ("platform", "lib_deps", "platform_packages") or not value or value.startswith("${") or value == "native":
            continue
        exact = re.search(r"@\s*\d+(\.\d+)+\s*$|#(v?\d[\w.]*|[0-9a-f]{40})$", value)
        archive = re.search(r"https://\S*(/download/|/tags/)\S*\.zip$", value)
        if not (exact or archive):
            yield f"{path}:{n}: not pinned to an exact version: {value}"


def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--strip":
        for path in sys.argv[2:]:
            strip_jpeg(path)
        return
    problems, seen = [], set()
    for path, blob in index():
        seen.add(path)
        if BAD_NAME.search(path) and not OK_NAME.search(path):
            problems.append(f"{path}: this kind of file must not be committed")
        if path.lower().endswith((".jpg", ".jpeg", ".png", ".webp")):
            if 0x8825 in exif_tags(blob)[0] or b"GPSLatitude" in blob:
                problems.append(f"{path}: photo contains its GPS location (fix: check_repo.py --strip)")
        if b"\0" in blob[:8000]:
            continue
        text = blob.decode("utf-8", "replace")
        problems += check_text(path, text)
        if path.endswith("platformio.ini"):
            problems += check_pins(path, text)
    problems += [f"{name}: missing" for name in REQUIRED if name not in seen]
    for p in problems:
        print(p)
    if problems:
        sys.exit(f"\n{len(problems)} problem(s). For a false alarm, add '{ALLOW}' to the line.")
    print(f"OK: {len(seen)} files checked")


if __name__ == "__main__":
    main()
