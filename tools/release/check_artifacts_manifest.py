#!/usr/bin/env python3
"""
check_artifacts_manifest.py — cio' che release.yml allega coincide con
artifacts.json? (D218, FASE 48, cancello 5).

Due controlli:
  1. L'elenco di file nel comando `gh release create` dentro
     .github/workflows/release.yml e' esattamente lo stesso insieme di file
     elencati in tools/release/artifacts.json (stesso conteggio, stessi
     nomi, nessuno in piu' o in meno).
  2. Il testo generato da gen_release_text.py e' allineato a README.md
     (stesso controllo di --check, richiamato qui cosi' un solo comando
     verifica tutta la catena).

E' un controllo **statico**: legge i due file di testo, non esegue la CI e
non scarica niente. Va lanciato da CI (job leggero, nessuna build) cosi'
togliere un file da uno dei due posti si vede subito, non il giorno della
release.

Uso:
  tools/release/check_artifacts_manifest.py
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
ARTIFACTS_JSON = REPO_ROOT / "tools" / "release" / "artifacts.json"
RELEASE_YML = REPO_ROOT / ".github" / "workflows" / "release.yml"
README = REPO_ROOT / "README.md"

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_release_text  # noqa: E402


CANALI = ("pubblico", "aggiornamenti")
MAX_PUBBLICI = 3  # FASE 132: solo i tre installatori


def carica() -> list[dict]:
    return json.loads(ARTIFACTS_JSON.read_text(encoding="utf-8"))["artifacts"]


def file_del_manifesto() -> set[str]:
    return {a["file"] for a in carica()}


def errori_canali(artifacts: list[dict]) -> list[str]:
    """FASE 132a: ogni voce ha un canale valido; un file letto dal manifesto
    non puo' stare nel canale pubblico; il canale pubblico ha al massimo 3 file."""
    err = []
    for a in artifacts:
        if a.get("canale") not in CANALI:
            err.append(f"{a['file']}: canale mancante o sconosciuto ({a.get('canale')!r})")
        elif a.get("letto_dal_manifesto") and a["canale"] == "pubblico":
            err.append(f"{a['file']}: letto dal manifesto ma nel canale pubblico "
                       "(gli aggiornamenti si fermerebbero se sparisse o cambiasse nome)")
    pubblici = [a["file"] for a in artifacts if a.get("canale") == "pubblico"]
    if len(pubblici) > MAX_PUBBLICI:
        err.append(f"canale pubblico con {len(pubblici)} file (massimo {MAX_PUBBLICI}): " + ", ".join(pubblici))
    return err


def file_allegati_da_release_yml() -> dict[str, set[str]]:
    """Per ogni `gh release create ... --title` del workflow, i file `<cartella>/<nome>`
    allegati, divisi per canale: il canale lo dice `--repo "$REPO_AGGIORNAMENTI"` o
    `--repo "$REPO_PUBBLICO"`. Ancorato a inizio riga per non prendere i commenti."""
    testo = RELEASE_YML.read_text(encoding="utf-8")
    blocchi = re.findall(r"^\s*gh release create.*?--title", testo, re.DOTALL | re.MULTILINE)
    if not blocchi:
        raise SystemExit(
            "ERRORE: non trovo il blocco 'gh release create ... --title' "
            f"in {RELEASE_YML}. Il workflow e' cambiato: aggiorna questo "
            "script o il pattern non protegge piu' niente."
        )
    out: dict[str, set[str]] = {"pubblico": set(), "aggiornamenti": set()}
    for blocco in blocchi:
        m = re.search(r'--repo "\$REPO_(PUBBLICO|AGGIORNAMENTI)"', blocco)
        if not m:
            raise SystemExit("ERRORE: un 'gh release create' non dichiara --repo \"$REPO_PUBBLICO|AGGIORNAMENTI\".")
        canale = "pubblico" if m.group(1) == "PUBBLICO" else "aggiornamenti"
        for token in blocco.replace("\\", " ").split():
            if "/" in token and not token.startswith("--"):
                out[canale].add(token.split("/", 1)[1])
    return out


def main() -> int:
    errori = []

    errori.extend(errori_canali(carica()))
    manifesto = file_del_manifesto()
    per_canale = file_allegati_da_release_yml()
    allegati = per_canale["pubblico"] | per_canale["aggiornamenti"]
    for a in carica():
        if a.get("canale") in CANALI and a["file"] not in per_canale[a["canale"]] and a["file"] in allegati:
            errori.append(f"{a['file']}: dichiarato nel canale {a['canale']} ma allegato all'altro in release.yml")

    solo_in_manifesto = manifesto - allegati
    solo_in_release_yml = allegati - manifesto

    if solo_in_manifesto:
        errori.append(
            "In artifacts.json ma MAI allegati da release.yml: "
            + ", ".join(sorted(solo_in_manifesto))
        )
    if solo_in_release_yml:
        errori.append(
            "Allegati da release.yml ma assenti da artifacts.json: "
            + ", ".join(sorted(solo_in_release_yml))
        )

    print(f"-- artifacts.json: {len(manifesto)} voci --")
    for n in sorted(manifesto):
        print(f"  {n}")
    print(f"-- release.yml (gh release create): {len(allegati)} file --")
    for n in sorted(allegati):
        print(f"  {n}")
    print()

    blocco_generato = gen_release_text.genera_testo()
    testo_readme = README.read_text(encoding="utf-8")
    try:
        atteso = gen_release_text._sostituisci_blocco(testo_readme, blocco_generato)
    except SystemExit as exc:
        errori.append(str(exc))
        atteso = None

    if atteso is not None and atteso != testo_readme:
        errori.append(
            "README.md non riflette artifacts.json: rilancia "
            "'tools/release/gen_release_text.py --write README.md'."
        )

    if errori:
        print("FALLITO:", file=sys.stderr)
        for e in errori:
            print(f"  - {e}", file=sys.stderr)
        return 1

    print("OK: release.yml, artifacts.json e README.md sono allineati.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
