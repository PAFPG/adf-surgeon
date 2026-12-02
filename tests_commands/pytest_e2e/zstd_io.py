"""Helpers for fixtures stored compressed as ``*.zst`` (Zstandard).

Disk images compress very well (an 880 KB ADF is usually 25-500 KB), and decompressing one takes
about a millisecond, so the test runner unpacks them on the fly: a shared image named in a
command is decompressed into the case's sandbox, and an expected result image is decompressed
in memory to compare its CRC32.

Needs Python 3.14+ (standard library ``compression.zstd``) or ``pip install zstandard``.
Level 6 is the default for writing: compared with level 3 it saves a couple of percent, while
levels above 9 cost tens of times more time for well under one percent.
"""
from __future__ import annotations

from pathlib import Path

LEVEL = 6
SUFFIX = ".zst"

try:
    from compression import zstd as _zstd  # Python 3.14+

    def _compress(data: bytes, level: int) -> bytes:
        return _zstd.compress(data, level=level)

    def _decompress(data: bytes) -> bytes:
        return _zstd.decompress(data)

except ImportError:
    try:
        import zstandard as _zstandard

        def _compress(data: bytes, level: int) -> bytes:
            return _zstandard.ZstdCompressor(level=level).compress(data)

        def _decompress(data: bytes) -> bytes:
            return _zstandard.ZstdDecompressor().decompressobj().decompress(data)

    except ImportError:
        _compress = None
        _decompress = None


def _require() -> None:
    if _decompress is None:
        raise RuntimeError("Compressed fixtures (*.zst) need Python 3.14+ or the 'zstandard' package (pip install zstandard).")


def is_compressed(path: Path | str) -> bool:
    return str(path).lower().endswith(SUFFIX)


def decompress(data: bytes) -> bytes:
    _require()
    return _decompress(data)


def compress(data: bytes, level: int = LEVEL) -> bytes:
    _require()
    return _compress(data, level)


def read_bytes(path: Path | str) -> bytes:
    """Contents of a fixture; a ``.zst`` file is decompressed in memory."""
    data = Path(path).read_bytes()
    return decompress(data) if is_compressed(path) else data


def write_fixture(path: Path | str, data: bytes) -> None:
    """Write a fixture, compressing it when the name ends with ``.zst``."""
    Path(path).write_bytes(compress(data) if is_compressed(path) else data)


def uncompressed_name(name: str) -> str:
    return name[: -len(SUFFIX)] if name.lower().endswith(SUFFIX) else name
