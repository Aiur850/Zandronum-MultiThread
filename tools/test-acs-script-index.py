"""Exercise script lookup and unload with two maps and three generated ACS libraries."""
import argparse
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import zipfile


def words(*values):
    return struct.pack("<" + "I" * len(values), *values)


def library(entries, old=False):
    program = bytearray()
    table = bytearray()
    for number, kind, code in entries:
        address = 8 + len(program)
        if old:
            table += words(number + kind * 1000, address, 0)
        else:
            table += struct.pack("<hhII", number, kind, address, 0)
        program += words(*code)
    if old:
        return b"ACS\0" + words(8 + len(program)) + program + words(len(entries)) + table + words(0)
    return (b"ACSE" + words(8 + len(program)) + program + b"SPTR" + words(len(table)) +
            table + b"LIBR" + words(0))


def make_fixture(output):
    header = (Path(__file__).resolve().parents[1] / "src/p_acs.h").read_text(encoding="latin1")
    names = re.findall(r"\bPCD_[A-Z0-9_]+\b", header[header.index("PCD_NOP"):])
    ops = {name: names.index(name) for name in set(names)}

    def marker(n):
        return [ops["PCD_BEGINPRINT"], ops["PCD_PUSHNUMBER"], n, ops["PCD_PRINTNUMBER"],
                ops["PCD_ENDLOG"], ops["PCD_TERMINATE"]]

    # ACS_Execute calls one duplicate across modules, one later-module script,
    # a legacy closed/open pair and a missing script. The open scripts also run.
    launch = []
    for number in (50, 51, 52, 250):
        launch.extend([ops["PCD_LSPEC2DIRECT"], 80, number, 0])
    with zipfile.ZipFile(output, "w") as pk3:
        pk3.writestr("LOADACS", "CHECKA\nCHECKB\nCHECKC\n")
        pk3.writestr("acs/CHECKA.o", library([(12, 1, launch + marker(970001)), (50, 0, marker(970002))]))
        pk3.writestr("acs/CHECKB.o", library([(50, 0, marker(970003)), (51, 0, marker(970004))]))
        pk3.writestr("acs/CHECKC.o", library([(52, 1, marker(970005)), (52, 0, marker(970006))], old=True))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--iwad", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="zan-script-index-") as tmp:
        folder = Path(tmp)
        make_fixture(folder / "check.pk3")
        for asset in args.exe.resolve().parent.iterdir():
            if asset.is_file() and asset.suffix.lower() in (".dll", ".pk3"):
                shutil.copyfile(asset, folder / asset.name)
        exe = folder / "zandronum.exe"
        shutil.copyfile(args.exe, exe)
        command = [str(exe), "-stdout", "-noautoload", "-nosound", "-iwad", str(args.iwad.resolve()),
                   "-file", "check.pk3", "-config", str(folder / "test.ini"), "-width", "800",
                   "-height", "600", "+fullscreen", "0", "+vid_renderer", "1",
                   "+vid_activeinbackground", "1", "+vid_maxfps", "60", "+map", "MAP01",
                   "-mtrenderbench", "+mt_render_frames", "4000", "-renderbench-setup",
                   "wait 70; map MAP02", "-renderbench-seconds", "5", "-renderbench-quit"]
        process = subprocess.run(command, cwd=folder, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                 timeout=45, text=True, errors="replace")
        log = process.stdout
        markers = re.findall(r"^97000\d$", log, re.M)
        if (process.returncode or "MAP02" not in log or log.count("Unknown script 250") != 2 or
                markers != ["970005", "970001", "970006", "970004", "970002"] * 2):
            raise RuntimeError(log[-2000:])
        print("ACS script priority, legacy duplicates, missing scripts and level reload passed")


if __name__ == "__main__":
    main()
