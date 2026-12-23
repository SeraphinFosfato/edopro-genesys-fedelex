#!/usr/bin/env python3
"""Test di fetch_assets.py con un archivio finto: hash giusto, hash sbagliato, voce mancante."""
import hashlib, json, sys, tempfile, unittest, zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fetch_assets  # noqa: E402


class T(unittest.TestCase):
    def setUp(self):
        self.d = Path(tempfile.mkdtemp())
        self.zip = self.d / "a.zip"
        with zipfile.ZipFile(self.zip, "w") as z:
            z.writestr("P/textures/act.png", "x")
            z.writestr("P/fonts/f.otf", "y")
            z.writestr("P/altro.txt", "non richiesto")
        h = hashlib.sha256(self.zip.read_bytes()).hexdigest()
        self.cfg = {"sorgente": {"sha256": h},
                    "estrai": [{"da": "P/textures/act.png", "a": "textures/act.png"},
                               {"da": "P/fonts/f.otf", "a": "fonts/f.otf"}]}

    def test_hash_giusto_estrae_solo_le_voci(self):
        out = self.d / "o"
        fetch_assets.estrai(self.cfg, self.zip, out)
        self.assertEqual((out / "textures/act.png").read_text(), "x")
        self.assertFalse((out / "altro.txt").exists())

    def test_hash_sbagliato_non_estrae(self):
        self.cfg["sorgente"]["sha256"] = "0" * 64
        out = self.d / "o"
        with self.assertRaises(SystemExit):
            fetch_assets.estrai(self.cfg, self.zip, out)
        self.assertFalse(out.exists())

    def test_voce_mancante_non_estrae(self):
        self.cfg["estrai"].append({"da": "P/manca.png", "a": "manca.png"})
        out = self.d / "o"
        with self.assertRaises(SystemExit):
            fetch_assets.estrai(self.cfg, self.zip, out)
        self.assertFalse(out.exists())

    def test_destinazione_fuori_cartella(self):
        self.cfg["estrai"][0]["a"] = "../fuori.png"
        with self.assertRaises(SystemExit):
            fetch_assets.estrai(self.cfg, self.zip, self.d / "o")


if __name__ == "__main__":
    unittest.main()
