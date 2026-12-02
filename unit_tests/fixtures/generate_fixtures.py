"""Generate the disk images used by the unit tests from scratch.

Nothing here is third-party content: the images are created with as.exe itself
(`image create`, `fs delete`) from the small text files written below, and the two
bootblock images get hand-assembled boot code that only has to match the byte
patterns recognised by adf_get_bootblock_sectors().

    python unit_tests/fixtures/generate_fixtures.py [path\\to\\as.exe]

Run it from the repository root. The generated files are committed, so this is only
needed to regenerate them. The images are stored as *.adf.zst (run_unit_tests.py unpacks them for a test run);
dos7-lfn.adf is not generated.
"""
from __future__ import annotations

import hashlib
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
SECTOR = 512
ROOTBLOCK = 880

# Boot code recognised by the bootblock analyser (m68k byte patterns).
MOVE_L_IMM = bytes([0x23, 0x7C])        # MOVE.L #imm32,d16(A1)
JSR_LVO = bytes([0x4E, 0xAE, 0xFE, 0x38])  # JSR -$1C8(A6)  (DoIO)
RTS = bytes([0x4E, 0x75])

# Table-driven loader: (sector count, destination address, first sector)
TABLE_RANGES = [(1, 0x60000, 1060), (1, 0x60200, 1128), (1, 0x60400, 1135),
                (42, 0x60600, 1146), (10, 0x65A00, 1189), (3, 0x66E00, 1276),
                (5, 0x67400, 1287)]


def run(as_exe: str, *arguments: str) -> None:
    subprocess.run([as_exe, *arguments], check=True, stdout=subprocess.DEVNULL, cwd=REPO)


def filler(label: str, size: int) -> bytes:
    out = bytearray()
    counter = 0
    while len(out) < size:
        out += hashlib.sha256(f"{label}:{counter}".encode()).digest()
        counter += 1
    return bytes(out[:size])


def bootblock_checksum(bootblock: bytes) -> int:
    """Amiga bootblock checksum over 1024 bytes with the checksum field (offset 4) zeroed."""
    total = 0
    for offset in range(0, 1024, 4):
        total += int.from_bytes(bootblock[offset:offset + 4], "big")
        if total > 0xFFFFFFFF:
            total = (total & 0xFFFFFFFF) + 1
    return (~total) & 0xFFFFFFFF


def set_boot_code(image: bytearray, code: bytes) -> None:
    boot = bytearray(1024)
    boot[0:4] = image[0:4]                      # "DOS" + filesystem flag
    boot[8:12] = ROOTBLOCK.to_bytes(4, "big")
    boot[12:12 + len(code)] = code
    boot[4:8] = bootblock_checksum(bytes(boot)).to_bytes(4, "big")
    image[0:1024] = boot


def loader_code(first_sector: int, sector_count: int, address: int) -> bytes:
    def move(value: int, displacement: int) -> bytes:
        return MOVE_L_IMM + value.to_bytes(4, "big") + displacement.to_bytes(2, "big")
    return (move(sector_count * SECTOR, 0x24) + move(address, 0x28) + move(first_sector * SECTOR, 0x2C)
            + JSR_LVO + RTS)


def table_code(code_offset: int, table_offset: int) -> tuple[bytes, bytes]:
    lea = bytes([0x41, 0xFA]) + (table_offset - (code_offset + 2)).to_bytes(2, "big")
    loads = bytes([0x23, 0x58, 0x00, 0x24, 0x23, 0x58, 0x00, 0x28, 0x23, 0x58, 0x00, 0x2C])
    code = lea + loads + JSR_LVO + RTS
    table = b"".join((count * SECTOR).to_bytes(4, "big") + address.to_bytes(4, "big") + (first * SECTOR).to_bytes(4, "big")
                     for count, address, first in TABLE_RANGES) + bytes(12)
    assert code_offset + len(code) <= table_offset
    return code, table


def file_header_sector(image: bytes, name: str) -> int:
    for sector in range(2, len(image) // SECTOR):
        block = image[sector * SECTOR:(sector + 1) * SECTOR]
        if int.from_bytes(block[0:4], "big") == 2 and int.from_bytes(block[508:512], "big") == 0xFFFFFFFD:
            length = block[432]
            if block[433:433 + length].decode("latin-1") == name:
                return sector
    raise SystemExit(f"file header of {name} not found")


try:
    from compression import zstd as _zstd  # Python 3.14+

    def zstd_compress(data: bytes) -> bytes:
        return _zstd.compress(data, level=6)

    def zstd_decompress(data: bytes) -> bytes:
        return _zstd.decompress(data)

except ImportError:
    import zstandard as _zstandard

    def zstd_compress(data: bytes) -> bytes:
        return _zstandard.ZstdCompressor(level=6).compress(data)

    def zstd_decompress(data: bytes) -> bytes:
        return _zstandard.ZstdDecompressor().decompressobj().decompress(data)


def store_compressed() -> None:
    """Keep the generated images as *.adf.zst; run_unit_tests.py unpacks them for a run and removes the plain files afterwards."""
    for name in ("normal", "ofs-deleted", "bootblock-loader", "bootblock-table"):
        raw = HERE / f"{name}.adf"
        (HERE / f"{name}.adf.zst").write_bytes(zstd_compress(raw.read_bytes()))
        raw.unlink()


def main() -> None:
    as_exe = sys.argv[1] if len(sys.argv) > 1 else str(REPO / "as.exe")
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)

        # normal.adf: OFS disk with a few files; also used for the filesystem integrity test.
        source = tmp_dir / "normal-src"
        (source / "docs").mkdir(parents=True)
        (source / "Sample_Document.info").write_bytes(filler("info", 700))
        (source / "docs" / "readme.txt").write_text("ADF Surgeon unit test fixture.\n", encoding="ascii")
        (source / "s").mkdir()
        (source / "s" / "startup-sequence").write_text("echo normal\n", encoding="ascii")
        run(as_exe, "image", "create", str(HERE / "normal.adf"), f"--from-dir={source}", "--fs=ofs")

        # ofs-deleted.adf: OFS disk where c/Echo (several data blocks) has been deleted.
        source = tmp_dir / "deleted-src"
        (source / "c").mkdir(parents=True)
        (source / "c" / "Echo").write_bytes(filler("echo", 1400))
        (source / "c" / "Keep").write_bytes(filler("keep", 300))
        interim = tmp_dir / "interim.adf"
        run(as_exe, "image", "create", str(interim), f"--from-dir={source}", "--fs=ofs")
        run(as_exe, "fs", "delete", str(interim), "c/Echo", f"--out={HERE / 'ofs-deleted.adf'}")

        # bootblock images start from a freshly created, bootable OFS disk.
        base = tmp_dir / "boot-base.adf"
        run(as_exe, "image", "create", str(base), "--fs=ofs", "--bootable")

        image = bytearray(base.read_bytes())
        set_boot_code(image, loader_code(first_sector=3, sector_count=18, address=0x70000))
        for sector in range(3, 21):             # the sectors the loader would read
            image[sector * SECTOR:(sector + 1) * SECTOR] = filler(f"loader-{sector}", SECTOR)
        (HERE / "bootblock-loader.adf").write_bytes(image)

        image = bytearray(base.read_bytes())
        code, table = table_code(code_offset=12, table_offset=64)
        set_boot_code(image, code)
        image[64:64 + len(table)] = table
        image[4:8] = b"\0\0\0\0"
        image[4:8] = bootblock_checksum(bytes(image[0:1024])).to_bytes(4, "big")
        for count, _, first in TABLE_RANGES:
            for sector in range(first, first + count):
                image[sector * SECTOR:(sector + 1) * SECTOR] = filler(f"table-{sector}", SECTOR)
        (HERE / "bootblock-table.adf").write_bytes(image)

    store_compressed()

    normal = zstd_decompress((HERE / "normal.adf.zst").read_bytes())
    print("normal.adf: Sample_Document.info header at sector", file_header_sector(normal, "Sample_Document.info"))


if __name__ == "__main__":
    main()
