"""Generate the shared disk images used by the e2e tests from scratch.

Everything here is created by as.exe itself (image create / fs ... / sector ...) from
the small texts and filler bytes below, so the images contain no third-party content.
The images are committed; run this only to regenerate them (the dates stored in the
images change, so the expected outputs of the cases using them must be regenerated too).

    python tests_commands/_shared/generate_shared_fixtures.py [path\\to\\as.exe]

Run it from the repository root with a built dev as.exe. The ADF images are written as
*.adf.zst (see tests_commands/pytest_e2e/zstd_io.py); other files stay as they are.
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
BAD_SECTOR_MARKER = b"-=[BAD SECTOR]=-"


def filler(label: str, size: int) -> bytes:
    out = bytearray()
    counter = 0
    while len(out) < size:
        out += hashlib.sha256(f"{label}:{counter}".encode()).digest()
        counter += 1
    return bytes(out[:size])


def versioned(version: str, body: bytes) -> bytes:
    """Prefix a file body with an AmigaDOS $VER string, keeping the total size unchanged."""
    marker = b"\x00$VER: " + version.encode("ascii") + b"\x00"
    return marker + body[: len(body) - len(marker)]


def text_blob(lines: list[str]) -> bytes:
    return ("\n".join(lines) + "\n").encode("latin-1")


class Tool:
    def __init__(self, exe: str, work: Path) -> None:
        self.exe = exe
        self.work = work

    def run(self, *args: str) -> None:
        subprocess.run([self.exe, *args], check=True, stdout=subprocess.DEVNULL, cwd=self.work)

    def create(self, name: str, source: Path, fs: str = "ofs", label: str | None = None, bootable: bool = False) -> Path:
        out = self.work / name
        args = ["image", "create", str(out), f"--from-dir={source}", f"--fs={fs}"]
        if bootable:
            args.append("--bootable")
        self.run(*args)
        if label:
            self.apply("image", "label", out, label)
        return out

    def apply_bam(self, sub: str, adf: Path, sector: str) -> None:
        """`fs bam <sub> <adf> <sector>` takes the sub-command before the image."""
        tmp = adf.with_name(adf.stem + "_tmp.adf")
        self.run("fs", "bam", sub, adf.name, sector, f"--out={tmp.name}")
        if tmp.exists():
            tmp.replace(adf)

    def apply(self, group: str, command: str, adf: Path, *params: str) -> None:
        """Run `as <group> <command> <adf> <params> --out=<tmp>` and move the result back over adf."""
        tmp = adf.with_name(adf.stem + "_tmp.adf")
        self.run(group, command, adf.name, *params, f"--out={tmp.name}")  # relative names: cwd is the work dir
        if tmp.exists():  # nothing is written when the command changes nothing
            tmp.replace(adf)


def header_sector(image: bytes, name: str, secondary_type: int) -> int:
    """Sector of the header block of a file (secondary type -3) or directory (2) called `name`."""
    wanted = secondary_type & 0xFFFFFFFF
    for sector in range(2, len(image) // SECTOR):
        block = image[sector * SECTOR:(sector + 1) * SECTOR]
        if int.from_bytes(block[0:4], "big") == 2 and int.from_bytes(block[508:512], "big") == wanted:
            if block[433:433 + block[432]].decode("latin-1") == name:
                return sector
    raise SystemExit(f"header of {name} not found")


def build_sources(root: Path) -> dict[str, Path]:
    # ---- pub1: a small OFS disk with the kinds of content the commands need
    pub1 = root / "PUB1"
    for directory in ("s", "c", "l", "libs", "fonts", "docs", "devs"):
        (pub1 / directory).mkdir(parents=True)
    (pub1 / "s" / "startup-sequence").write_bytes(text_blob([
        "; sample startup", "echo DF0: SYSTEM disk", "path c: add", "c/dir DF0:", "endcli"]))
    (pub1 / "c" / "Echo").write_bytes(filler("echo", 1400))
    (pub1 / "c" / "Dir").write_bytes(versioned("Dir 2.0 (05.06.1993)", filler("dir", 2300)))
    (pub1 / "c" / "Wait").write_bytes(filler("wait", 700))
    (pub1 / "l" / "Disk-Validator").write_bytes(filler("validator", 1850))
    (pub1 / "libs" / "test.library").write_bytes(versioned("test.library 1.2 (01.01.1992)", filler("lib", 5200)))
    (pub1 / "libs" / "other.library").write_bytes(versioned("other.library 40.7 (23.09.1998)", filler("other", 900)))
    (pub1 / "devs" / "system-configuration").write_bytes(filler("devcfg", 232))
    (pub1 / "fonts" / "readme.font").write_bytes(text_blob(["fonts/topaz.font is the system font", "end"]))
    (pub1 / "docs" / "changes.txt").write_bytes(text_blob(
        [f"v1.{i}: change number {i} in the sample documentation" for i in range(1, 40)]))
    (pub1 / "docs" / "readme.txt").write_bytes(text_blob(["Virus protection is not included in this sample disk.", "Second line."]))
    (pub1 / "docs" / "VirEx_notes").write_bytes(b"Check: Virus scanner notes\nThese are plain test notes.\n")
    (pub1 / "docs" / "latin2.txt").write_bytes("Zażółć gęślą jaźń.\n".encode("iso8859-2"))
    (pub1 / "docs" / "utf8.txt").write_bytes("Grüße aus Åre.\n".encode("utf-8"))
    (pub1 / "docs" / "loader.txt").write_bytes(text_blob(["The aload command loads data into memory.", "End."]))
    (pub1 / "Poems.txt").write_bytes(text_blob(["Roses are red", "Violets are blue"]))
    (pub1 / "Portrait.txt").write_bytes(text_blob(["A portrait, described in words."]))
    (pub1 / "sample_game").write_bytes(filler("game", 6100))
    (pub1 / "IRAK").write_bytes(b"IRAK marker followed by padding\n" + filler("irak", 600))
    (pub1 / "PARADOX_intro").write_bytes(b"PARADOX intro file\n" + filler("paradox", 900))
    (pub1 / "xxx").write_bytes(filler("xxx", 300))
    (pub1 / "INTRO").write_bytes(filler("intro", 1100))
    (pub1 / "hidden_script").write_bytes(text_blob(["; script", "echo hidden"]))

    # ---- FFS disk with duplicated data (identical files, identical tracks)
    ffs = root / "PUBFFS"
    (ffs / "data").mkdir(parents=True)
    block = filler("duplicate", 4096)
    (ffs / "data" / "copy_a.bin").write_bytes(block * 3)
    (ffs / "data" / "copy_b.bin").write_bytes(block * 3)
    (ffs / "data" / "unique.bin").write_bytes(filler("unique", 5000))
    (ffs / "readme.txt").write_bytes(text_blob(["FFS test disk with duplicated blocks"]))
    # FFS data blocks start with file data, so these markers sit at the start of a sector
    (ffs / "IRAK").write_bytes(b"IRAK marker file\n" + filler("irak-ffs", 700))
    (ffs / "PARADOX").write_bytes(b"PARADOX marker file\n" + filler("paradox-ffs", 800))
    return {"pub1": pub1, "ffs": ffs}


def main() -> None:
    exe = sys.argv[1] if len(sys.argv) > 1 else str(REPO / "as.exe")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        tool = Tool(exe, work)
        sources = build_sources(work)

        pub1 = tool.create("pub1.adf", sources["pub1"], label="PUB1")
        ffs = tool.create("pub-ffs.adf", sources["ffs"], fs="ffs", label="PUBFFS")

        # pub2: pub1 with a few differences (compare, copy-dates, deleted files)
        pub2 = work / "pub2.adf"
        pub2.write_bytes(pub1.read_bytes())
        tool.apply("fs", "delete", pub2, "docs/changes.txt")
        tool.apply("fs", "delete", pub2, "c/Wait")
        tool.apply("fs", "comment", pub2, "fonts", "Font files")
        tool.apply("fs", "protect", pub2, "Poems.txt", "+sp")
        tool.apply("fs", "date", pub2, "sample_game", "01.02.2024")
        (work / "newfile.txt").write_bytes(text_blob(["a file that exists only on pub2"]))
        tool.apply("fs", "import", pub2, "newfile.txt", "docs/")
        tool.apply("image", "label", pub2, "PUB2")

        # pub-deleted: OFS disk with files deleted (undelete / clean deleted)
        deleted = work / "pub-deleted.adf"
        deleted.write_bytes(pub1.read_bytes())
        for path in ("c/Echo", "libs/test.library", "sample_game"):
            tool.apply("fs", "delete", deleted, path)

        # pub-orphans: a directory header wiped so its files become orphans
        orphans = work / "pub-orphans.adf"
        orphans.write_bytes(pub1.read_bytes())
        tool.apply("sector", "wipe", orphans, str(header_sector(pub1.read_bytes(), "docs", 2)))

        # damaged variants for repair / fix-checksum / fix-dates / bam
        nobb = work / "pub-nobb.adf"
        nobb.write_bytes(pub1.read_bytes())
        tool.apply("sector", "wipe", nobb, "0-1")
        norb = work / "pub-norb.adf"
        norb.write_bytes(pub1.read_bytes())
        tool.apply("sector", "wipe", norb, "880")
        nobbrb = work / "pub-nobb-rb.adf"
        nobbrb.write_bytes(pub1.read_bytes())
        tool.apply("sector", "wipe", nobbrb, "0-1,880")

        baddates = work / "pub-baddates.adf"
        baddates.write_bytes(pub1.read_bytes())
        tool.apply("fs", "date", baddates, "sample_game", "01.01.2099")
        tool.apply("fs", "date", baddates, "IRAK", "01.01.2098")

        badbam = work / "pub-badbam.adf"
        badbam.write_bytes(pub1.read_bytes())
        tool.apply_bam("mark-free", badbam, "889")
        tool.apply_bam("mark-used", badbam, "1500")

        # blank / truncated / extended images for report
        data = pub1.read_bytes()
        (HERE / "pub-blank.adf").write_bytes(bytes(len(data)))
        (HERE / "pub-underdump.adf").write_bytes(data[: 880 * SECTOR - 40 * SECTOR + 17])
        (HERE / "pub-overdump.adf").write_bytes(data + filler("overdump", 5 * SECTOR + 123))

        # unrecognized sectors: filler in the free area and a block that looks like text
        junk = bytearray(data)
        for sector in (1000, 1001, 1002, 1010):
            junk[sector * SECTOR:(sector + 1) * SECTOR] = filler(f"junk-{sector}", SECTOR)
        (HERE / "pub-junk.adf").write_bytes(junk)

        # bad-sector markers (Greaseweazle style) and the matching good image
        good = bytearray(data)
        bad = bytearray(data)
        for sector in (1296, 1297, 900):
            bad[sector * SECTOR:(sector + 1) * SECTOR] = (BAD_SECTOR_MARKER * (SECTOR // len(BAD_SECTOR_MARKER) + 1))[:SECTOR]
        (HERE / "pub-good.adf").write_bytes(good)
        (HERE / "pub-bad.adf").write_bytes(bad)

        # an own bootblock image for sector import and small files for create/replace
        (HERE / "bb.dat").write_bytes(data[:1024])
        (HERE / "hello.bin").write_bytes(filler("hello", 200))
        (HERE / "replacement-long.bin").write_bytes(filler("replacement-long", 5000))
        (HERE / "replacement-short.bin").write_bytes(filler("replacement-short", 700))

        for adf in (pub1, pub2, ffs, deleted, orphans, nobb, norb, nobbrb, baddates, badbam):
            (HERE / adf.name).write_bytes(adf.read_bytes())

        # pub1 as a DMS archive, packed with adf2dms (a sibling project)
        adf2dms = REPO.parent / "adf2dms" / "build" / "adf2dms.exe"
        if adf2dms.is_file():
            subprocess.run([str(adf2dms), "--mode", "heavy2", str(pub1), str(HERE / "pub1.dms")],
                           check=True, stdout=subprocess.DEVNULL)
        else:
            print("adf2dms.exe not found, pub1.dms not regenerated")
        # store the images compressed (Zstandard); the test runner unpacks them on the fly
        sys.path.insert(0, str(HERE.parent / "pytest_e2e"))
        import zstd_io
        for raw in sorted(HERE.glob("*.adf")):
            raw.with_name(raw.name + zstd_io.SUFFIX).write_bytes(zstd_io.compress(raw.read_bytes()))
            raw.unlink()
        print("generated into", HERE)


if __name__ == "__main__":
    main()
