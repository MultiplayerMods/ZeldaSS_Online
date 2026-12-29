"""Small synthetic fixtures, runnable without game data."""

import io
import random
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from zipfile import ZipFile

import build
import lz11
import models
import voices


class Archives(unittest.TestCase):
    def test_lz11(self):
        noise = random.Random(42).randbytes(4096)
        # Include overlapping copies, length transitions and a full-window match.
        for n in (1, 2, 3, 4, 17, 18, 273, 274, 65809, 66000):
            data = b"x" * n
            self.assertEqual(lz11.decompress(lz11.compress(data)), data)
        data = noise * 3 + b"tail"
        self.assertEqual(lz11.decompress(lz11.compress(data)), data)
        with self.assertRaises(ValueError):
            lz11.decompress(bytes.fromhex("11 03 00 00 80 20 00"))

    def test_trial(self):
        original = {"oarc/PLSiren.arc": b"stock", "dat/item": b"shared"}
        custom = {"./oarc/PLSiren.arc": b"alt", "./dat/item": b"shared"}
        stock = lz11.compress(models.assemble(original))
        mod = lz11.compress(models.assemble(custom))
        packed = models.merge(stock, mod, False)
        self.assertEqual(
            models.arc(lz11.decompress(packed)),
            {**original, "oarc/FLSiren.arc": b"alt"},
        )
        custom["./dat/item"] = b"conflict"
        with self.assertRaises(ValueError):
            models.merge(stock, lz11.compress(models.assemble(custom)), False)

    def test_brsar_size(self):
        # Permit trailing data from replacement archives but reject short files.
        header = bytearray(64)
        header[:4] = b"RSAR"
        voices.write_u32(header, 8, 65)
        voices.write_u32(header, 16, 4)
        voices.write_u32(header, 32, 64)
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            voices.Brsar(io.BytesIO(header))
        with self.assertRaisesRegex(ValueError, "Version2"):
            voices.Brsar(io.BytesIO(header + bytes(161)))

    def test_wave_indices(self):
        # A minimal RWAR with three dummy wave entries and a 32-byte DATA header.
        wave = bytearray(224)
        wave[:4] = b"RWAR"
        wave[96:100] = b"DATA"
        voices.write_u32(wave, 24, 96)
        voices.write_u32(wave, 40, 3)
        for i in range(3):
            start = 128 + i * 32
            wave[start : start + 4] = b"RWAV"
            wave[start + 4] = i
            voices.write_u32(wave, start + 8, 32)
            wave[48 + 12 * i : 56 + 12 * i] = voices.words(start - 96, 32)
        result = voices.select_wave(wave, {0, 2})
        self.assertEqual(len(result), 192)
        self.assertEqual(result[128:], wave[128:160] + wave[192:])
        self.assertEqual(result[72:80], voices.words(64, 32))


class Inputs(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)

    def test_nested_zip(self):
        path = self.base / "model.zip"
        with ZipFile(path, "w") as z:
            for name in build.ARCHIVES:
                z.writestr("Linkle - HW/Linkle/romfs/" + name, name.encode())
            z.writestr("../unrelated", b"ignored")
        root = build.unpack(path, self.base / "work")
        for name in build.ARCHIVES:
            self.assertEqual((root / name).read_text(), name)
        self.assertFalse((self.base / "unrelated").exists())

    def test_version2(self):
        path = self.base / "voice.zip"
        with ZipFile(path, "w") as z:
            z.writestr("Version2/WZSound", b"example")
        sound = build.unpack(path, self.base / "work", voice=True)
        self.assertEqual(sound.read_bytes(), b"example")
        with ZipFile(path, "a") as z:
            z.writestr("another/WZSound.brsar", b"duplicate")
        with self.assertRaisesRegex(ValueError, "found 2"):
            build.unpack(path, self.base / "work2", voice=True)

    def test_unrenamed_voice(self):
        path = self.base / "Version2.zip"
        with ZipFile(path, "w") as z:
            z.writestr("Version2/Variant", b"RSARexample")
            z.writestr("Read Me.txt", b"Details")
        sound = build.unpack(path, self.base / "work", voice=True)
        self.assertEqual(sound.read_bytes(), b"RSARexample")
        self.assertEqual(build.unpack(self.base / "work", self.base, voice=True), sound)

    def test_no_prompt(self):
        romfs = self.base / "romfs"
        romfs.mkdir()
        linkle = self.base / build.LINKLE
        linkle.touch()
        voice = self.base / "Version2"
        voice.mkdir()
        with patch.object(build, "__file__", str(self.base / "build.py")):
            self.assertEqual(
                build.interactive(), (romfs, linkle, voice, self.base / "DualPack")
            )

    def test_existing_output(self):
        with self.assertRaisesRegex(ValueError, "Already exists"):
            build.build(self.base, self.base, self.base, self.base)

    def test_failed_build_cleanup(self):
        for name in [build.SOUND, *build.ARCHIVES]:
            file = self.base / name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(b"bad input")
        with patch("build.shutil.disk_usage") as usage:
            usage.return_value.free = 4 << 30
            with self.assertRaisesRegex(ValueError, "stock WZSound mismatch"):
                build.build(
                    self.base, self.base, self.base / build.SOUND, self.base / "out"
                )
        self.assertFalse((self.base / "out").exists())
        self.assertFalse(list(self.base.glob(".dual-*")))


if __name__ == "__main__":
    unittest.main()
