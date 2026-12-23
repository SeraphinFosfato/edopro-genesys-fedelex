#!/usr/bin/env python3
"""Test dei controlli di canale (FASE 132a, cancello 1)."""
import sys, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_artifacts_manifest as c  # noqa: E402


def v(f, canale, letto=False):
    return {"file": f, "canale": canale, "letto_dal_manifesto": letto}


class T(unittest.TestCase):
    def test_ok(self):
        self.assertEqual(c.errori_canali([v("a", "pubblico"), v("b", "aggiornamenti", True)]), [])

    def test_letto_dal_manifesto_non_puo_essere_pubblico(self):
        self.assertTrue(c.errori_canali([v("a", "pubblico", True)]))

    def test_piu_di_tre_pubblici(self):
        self.assertTrue(c.errori_canali([v(str(i), "pubblico") for i in range(4)]))

    def test_canale_mancante(self):
        self.assertTrue(c.errori_canali([{"file": "x"}]))

    def test_repo_reale_ok(self):
        self.assertEqual(c.errori_canali(c.carica()), [])


if __name__ == "__main__":
    unittest.main()
