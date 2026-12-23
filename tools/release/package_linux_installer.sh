#!/usr/bin/env bash
# Installatore Linux in un file solo (FASE 132a, punto 3): avvolge il tarball di
# bundle_linux.sh con makeself e lancia install.sh cosi' com'e'. Aggiunge
# textures/ e fonts/ (fetch_assets.py, hash verificato) accanto a install.sh.
#
# Uso: package_linux_installer.sh <tarball.tar.gz> <uscita.run> [archivio-ufficiale.zip]
# Serve `makeself` nel PATH (CI: apt-get install makeself).
set -euo pipefail
QUI="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TARBALL="${1:?tarball}"; OUT="${2:?uscita .run}"; ARCH="${3:-}"
MAKESELF="$(command -v makeself || command -v makeself.sh)" || { echo "ERRORE: makeself non trovato" >&2; exit 1; }
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
tar -xzf "$TARBALL" -C "$W"
PKG="$(find "$W" -mindepth 1 -maxdepth 1 -type d | head -1)"
[[ -x "$PKG/install.sh" ]] || { echo "ERRORE: install.sh assente nel tarball" >&2; exit 1; }
python3 -I "$QUI/fetch_assets.py" --out "$W/assets" ${ARCH:+--archivio "$ARCH"}
cp -r "$W/assets/textures" "$W/assets/fonts" "$PKG/"
"$MAKESELF" --nox11 "$PKG" "$OUT" "Fedelex" ./install.sh --yes
chmod +x "$OUT"
echo "Pronto: $OUT ($(du -h "$OUT" | cut -f1))"
