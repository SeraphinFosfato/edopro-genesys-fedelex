#!/usr/bin/env python3
"""
fetch_assets.py — scarica (o apre) l'archivio ufficiale di EDOPro indicato in
installer/sorgenti-asset.json, ne verifica lo SHA-256 ed estrae SOLO le voci
di "estrai" (FASE 132a, punto 4). Texture e font non si committano: il fork e'
pubblico e cosi' l'origine resta tracciata.

Si ferma PRIMA di estrarre se l'hash non coincide o se una voce manca: un
archivio diverso da quello misurato non produce un installatore a meta'.

Uso:
  tools/release/fetch_assets.py --out DIR [--archivio FILE] [--config JSON]
(--archivio salta il download: per i test o per una copia gia' scaricata)
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
import urllib.request
import zipfile
from pathlib import Path

CONFIG = Path(__file__).resolve().parent / "installer" / "sorgenti-asset.json"


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for blocco in iter(lambda: f.read(1 << 20), b""):
            h.update(blocco)
    return h.hexdigest()


def estrai(config: dict, archivio: Path, out: Path) -> None:
    atteso = config["sorgente"]["sha256"]
    trovato = sha256(archivio)
    if trovato != atteso:
        raise SystemExit(f"ERRORE: SHA-256 di {archivio.name} = {trovato}, atteso {atteso}. Nessun file estratto.")
    out = out.resolve()
    with zipfile.ZipFile(archivio) as z:
        nomi = set(z.namelist())
        mancanti = [v["da"] for v in config["estrai"] if v["da"] not in nomi]
        if mancanti:
            raise SystemExit("ERRORE: voci assenti nell'archivio: " + ", ".join(mancanti))
        for v in config["estrai"]:
            dest = (out / v["a"]).resolve()
            if out not in dest.parents:  # destinazione fuori da --out
                raise SystemExit(f"ERRORE: destinazione fuori dalla cartella: {v['a']}")
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(z.read(v["da"]))
    print(f"OK: {len(config['estrai'])} file estratti in {out} (archivio verificato {atteso[:12]}...)")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", required=True)
    ap.add_argument("--archivio", help="archivio gia' presente, niente download")
    ap.add_argument("--config", default=str(CONFIG))
    a = ap.parse_args()
    config = json.loads(Path(a.config).read_text(encoding="utf-8"))
    out = Path(a.out)
    if a.archivio:
        estrai(config, Path(a.archivio), out)
        return 0
    out.mkdir(parents=True, exist_ok=True)
    tmp = out / ".archivio.download"
    try:
        with urllib.request.urlopen(config["sorgente"]["url"], timeout=120) as r, tmp.open("wb") as f:
            while blocco := r.read(1 << 20):
                f.write(blocco)
        estrai(config, tmp, out)
    finally:
        tmp.unlink(missing_ok=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
