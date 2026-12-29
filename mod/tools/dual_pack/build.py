"""Create the two optional RomFS overlays for SSHD 1.0.1, entirely offline."""

import argparse
import hashlib
import shutil
import struct
import sys
import tempfile
from pathlib import Path
from zipfile import BadZipFile, ZipFile

import interface
import models
import voices

OBJECT = "Object/NX/ObjectPack.arc.LZ"
SOUND = "Sound/WZSound.brsar"
STAGES = ("D003_8", "S000", "S100", "S200", "S300")
ARCHIVES = [OBJECT] + [
    f"Stage/{s}/NX/{s}_stg_l{0 if s == 'D003_8' else 2}.arc.LZ" for s in STAGES
]
STOCK_SOUND = "6e4b9ad376df1d815326aa4e3d44de47872e3ebac57aee95cf28956a8a1ae960"
LINKLE = "linkle_-_hw_3d306.zip"
OUTPUT = "DualPack"


def single(items, label):
    matches = list(items)
    if len(matches) != 1:
        raise ValueError(f"Expected one {label}, found {len(matches)}")
    return matches[0]


def unpack(source, workspace, *, voice=False, paths=ARCHIVES):
    """Copy only the requested entries, never using ZIP paths as output paths."""
    if not voice and source.is_dir():
        if (source / OBJECT).is_file():
            return source
        obj = single(source.rglob("ObjectPack.arc.LZ"), "Linkle ObjectPack")
        return obj.parents[2]
    if voice and source.is_dir():
        return single(
            (
                p
                for p in source.rglob("*")
                if p.is_file() and is_sound(p.name, lambda p=p: p.open("rb"))
            ),
            "Version2 WZSound",
        )
    if voice and source.suffix.lower() != ".zip":
        return source
    with ZipFile(source) as archive:
        files = [entry for entry in archive.infolist() if not entry.is_dir()]
        for path in [SOUND] if voice else paths:
            if voice:
                candidates = (
                    f
                    for f in files
                    if is_sound(f.filename, lambda f=f: archive.open(f))
                )
            else:
                candidates = (
                    f
                    for f in files
                    if f.filename == path or f.filename.endswith("/" + path)
                )
            item = single(candidates, path)
            if item.file_size > (1024 if voice else 64) << 20:
                raise ValueError(f"Oversized input for {path}")
            target = workspace / path
            target.parent.mkdir(parents=True, exist_ok=True)
            with archive.open(item) as src, target.open("xb") as dst:
                shutil.copyfileobj(src, dst, 1 << 20)
    return workspace / SOUND if voice else workspace


def is_sound(name, opener):
    if Path(name).name.lower() == "wzsound" or name.lower().endswith(".brsar"):
        return True
    # Some downloads still have the author's variant name and no extension.
    with opener() as stream:
        return stream.read(4) == b"RSAR"


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(4 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def build(romfs, linkle, voice, out, *, ui_only=False):
    if out.exists():
        raise ValueError(f"Choose a new output path. Already exists: {out}")
    with_ui = ui_only or any((romfs / path).is_file() for path in interface.STOCK_PATHS)
    required = [] if ui_only else [*ARCHIVES, SOUND]
    if with_ui:
        required.extend(interface.STOCK_PATHS)
    for path in required:
        if not (romfs / path).is_file():
            raise ValueError(f"Missing stock file: {romfs / path}")
    out.parent.mkdir(parents=True, exist_ok=True)
    if not ui_only and shutil.disk_usage(out.parent).free < 3 << 30:
        raise ValueError("Free at least 3 GiB on the output drive")
    print("Checking stock files and extracting mod inputs...", flush=True)
    with tempfile.TemporaryDirectory(dir=out.parent, prefix=".dual-") as tmp:
        work = Path(tmp)
        pack = work / OUTPUT
        paths = [] if ui_only else ARCHIVES.copy()
        if with_ui:
            paths.extend(interface.MOD_PATHS)
        model = unpack(linkle, work, paths=paths)
        if with_ui:
            print("Building paired icons and dialogue...", flush=True)
            interface.build(romfs, model, pack / "DualLink/romfs")
        else:
            print(
                "No UI inputs found. Building the original model and voice pack only."
            )
        if ui_only:
            pack.rename(out)
            print(
                f"Done. Merge {out.resolve() / 'DualLink'} into your existing DualLink folder."
            )
            return
        female = unpack(voice, work, voice=True)
        stock = romfs / SOUND
        if digest(stock) != STOCK_SOUND:
            raise ValueError(
                "Select an unmodified SSHD 1.0.1 RomFS (stock WZSound mismatch)"
            )
        if (
            female.stat().st_size >= stock.stat().st_size
            and digest(female) == STOCK_SOUND
        ):
            raise ValueError("Select the Version2 replacement for --voice")
        for path in ARCHIVES:
            for root in (romfs, model):
                if not 0 < (root / path).stat().st_size <= 64 << 20:
                    raise ValueError(f"Unexpected file size: {root / path}")

        if (
            digest(model / OBJECT)
            != "bbcd76a7d409b9a10bef3c80554873ee62599917e1330c4c069e26c10fea439e"
        ):
            raise ValueError(f"Use the unmodified ObjectPack from {LINKLE}")

        print("[1/7] Building the dual sound archive...", flush=True)
        sound = pack / "DualVoice/romfs" / SOUND
        sound.parent.mkdir(parents=True)
        voices.build(stock, female, sound)
        for index, path in enumerate(ARCHIVES, 2):
            print(f"[{index}/7] Merging and verifying {path}...", flush=True)
            data = models.merge(
                (romfs / path).read_bytes(),
                (model / path).read_bytes(),
                path == OBJECT,
                progress=lambda pct: print(f"  Compressing {pct}%", flush=True),
            )
            target = pack / "DualLink/romfs" / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        pack.rename(out)
    print(f"Done. Install DualLink and DualVoice from {out.resolve()}")


def interactive(ui_only=False):
    here = Path(__file__).resolve().parent
    romfs = here / "romfs"
    linkle = here / LINKLE
    candidates = [
        here / n
        for n in ("Version2", "Version2.zip", "WZSound.brsar", "WZSound")
        if (here / n).exists()
    ]
    voice = candidates[0] if len(candidates) == 1 else None
    folder = "InterfaceUpdate" if ui_only else OUTPUT
    out = here / folder
    if romfs.is_dir() and linkle.is_file() and (voice or ui_only) and not out.exists():
        return romfs, linkle, voice, out
    try:
        import tkinter as tk
        from tkinter import filedialog
    except ImportError:
        raise ValueError(
            "Install Tk for file dialogs or use the CLI options in README.md"
        ) from None
    root = tk.Tk()
    root.withdraw()

    def pick(dialog, title):
        choice = dialog(title=title, parent=root)
        if not choice:
            raise SystemExit("Cancelled.")
        return Path(choice)

    try:
        if not romfs.is_dir():
            romfs = pick(
                filedialog.askdirectory,
                "Select unmodified SSHD 1.0.1 RomFS (contains Layout, CN and US)",
            )
        if not linkle.is_file():
            linkle = pick(filedialog.askopenfilename, "Select " + LINKLE)
        if not ui_only and not voice:
            voice = pick(
                filedialog.askopenfilename,
                "Select Version2 WZSound, WZSound.brsar or Version2.zip",
            )
        out = (
            pick(
                filedialog.askdirectory, f"Choose where to create a new {folder} folder"
            )
            / folder
        )
        return romfs, linkle, voice, out
    finally:
        root.destroy()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--romfs", required=True, type=Path, help="Unmodified game RomFS"
    )
    parser.add_argument(
        "--linkle", required=True, type=Path, help="Linkle ZIP or directory"
    )
    parser.add_argument(
        "--ui-only",
        action="store_true",
        help="Only build the interface files for an existing pack",
    )
    parser.add_argument(
        "--voice",
        type=Path,
        help="Version2 sound archive, directory or ZIP",
    )
    parser.add_argument("--out", required=True, type=Path, help="New output directory")
    if sys.version_info < (3, 10):
        raise SystemExit("Python 3.10 or later is required")
    try:
        if not sys.argv[1:] or sys.argv[1:] == ["--ui-only"]:
            ui_only = len(sys.argv) > 1
            build(*interactive(ui_only), ui_only=ui_only)
        else:
            args = parser.parse_args()
            if not args.voice and not args.ui_only:
                parser.error("--voice is required for a full build")
            build(**vars(args))
    except (
        OSError,
        ValueError,
        KeyError,
        IndexError,
        struct.error,
        BadZipFile,
        RuntimeError,
    ) as exc:
        raise SystemExit(f"Build failed: {exc}") from None


if __name__ == "__main__":
    main()
