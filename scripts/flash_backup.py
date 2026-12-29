"""Back up or restore the ES3C35P's full 16MB flash.

  python scripts/flash_backup.py backup  PORT
  python scripts/flash_backup.py restore PORT

Needs: pip install esptool
Reads in 256KB chunks, because one long read can drop out over the board's
native USB. If it stops, run it again and it resumes.
"""
import hashlib
import pathlib
import subprocess
import sys

SIZE, CHUNK = 0x1000000, 0x40000
OUT = pathlib.Path("es3c35p_factory.bin")
PARTS = pathlib.Path("flash_chunks")


def esptool(port, *args):
    return subprocess.run(
        [sys.executable, "-m", "esptool", "--chip", "esp32s3", "--port", port, *args]
    ).returncode


def backup(port):
    if OUT.exists():
        sys.exit(f"{OUT} already exists. Move it first so it isn't overwritten.")
    PARTS.mkdir(exist_ok=True)
    files = []
    for off in range(0, SIZE, CHUNK):
        f = PARTS / f"{off:08x}.bin"
        files.append(f)
        if f.exists() and f.stat().st_size == CHUNK:
            continue
        for _ in range(3):
            if esptool(port, "read_flash", hex(off), hex(CHUNK), str(f)) == 0:
                break
        else:
            f.unlink(missing_ok=True)
            sys.exit(f"Read failed at {off:#x}. Replug the board and run this again to resume.")
    data = b"".join(f.read_bytes() for f in files)
    if len(data) != SIZE:
        sys.exit("Backup is the wrong size. Delete flash_chunks and try again.")
    OUT.write_bytes(data)
    print(f"\nSaved {OUT} ({len(data)} bytes)\nsha256 {hashlib.sha256(data).hexdigest()}")


def restore(port):
    if not OUT.exists() or OUT.stat().st_size != SIZE:
        sys.exit(f"{OUT} is missing or not 16MB, so nothing was written.")
    sys.exit(esptool(port, "write_flash", "--flash_mode", "keep", "--flash_freq", "keep",
                     "--flash_size", "keep", "0x0", str(OUT)))


if len(sys.argv) != 3 or sys.argv[1] not in ("backup", "restore"):
    sys.exit(__doc__)
{"backup": backup, "restore": restore}[sys.argv[1]](sys.argv[2])
