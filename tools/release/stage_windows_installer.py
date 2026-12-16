#!/usr/bin/env python3
"""
stage_windows_installer.py — prepara la cartella che fedelex.iss impacchetta
(FASE 132a, punto 2): il pacchetto Windows di oggi (ygopro.exe = launcher,
bin/ygoprodll.exe, strings/, notices/) + config/configs.json (nostro, da
installer/installer-data/) + textures/ e fonts/ presi dalla distribuzione
ufficiale (fetch_assets.py, hash verificato).

Uso: stage_windows_installer.py --package ZIP --out DIR [--archivio FILE]
"""
import argparse, shutil, subprocess, sys, zipfile
from pathlib import Path

QUI = Path(__file__).resolve().parent
ATTESI = ["ygopro.exe", "bin/ygoprodll.exe", "strings/fedelex.conf", "config/configs.json",
          "fonts/NotoSansJP-Regular.otf", "textures/cover.png", "textures/CREDITS.md.txt"]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--package", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--archivio")
    a = ap.parse_args()
    out = Path(a.out)
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    with zipfile.ZipFile(a.package) as z:
        z.extractall(out)
    (out / "config").mkdir(exist_ok=True)
    shutil.copy(QUI / "installer" / "installer-data" / "configs.json", out / "config" / "configs.json")
    cmd = [sys.executable, "-I", str(QUI / "fetch_assets.py"), "--out", str(out)]
    if a.archivio:
        cmd += ["--archivio", a.archivio]
    if subprocess.run(cmd).returncode:
        return 1
    mancanti = [p for p in ATTESI if not (out / p).is_file()]
    if mancanti:
        print("ERRORE: nella cartella dell'installatore mancano:", *mancanti, file=sys.stderr)
        return 1
    print(f"OK: cartella dell'installatore pronta in {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
