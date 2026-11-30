# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for outils.json and scripts/outils.py.

outils.json is the single source of the Arduino tool versions: the files of
the library that name a tool version must agree with it (the workflows are
checked by test_workflow_versions.py), and the downstream repositories read it
at the tag of the library.
"""

from __future__ import annotations

import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPTS = ROOT / "scripts"

CLES = {
    "platformio-core",
    "ststm32",
    "framework-arduinoststm32",
    "stm32duino",
    "STM32duinoBLE",
    "arduino-cli",
}


def load(name: str, filename: str):
    spec = importlib.util.spec_from_file_location(name, SCRIPTS / filename)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


outils = load("outils", "outils.py")


def valides(**changes: str) -> dict[str, str]:
    """A valid set of versions, with some values replaced."""
    versions = {
        "platformio-core": "6.1.19",
        "ststm32": "20.0.0",
        "framework-arduinoststm32": "4.30100.0",
        "stm32duino": "3.1.0",
        "STM32duinoBLE": "1.5.0",
        "arduino-cli": "1.6.0",
    }
    versions.update(changes)
    return versions


class ChargerTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.chemin = Path(self._tmp.name) / "outils.json"

    def ecrire(self, contenu: dict) -> None:
        self.chemin.write_text(json.dumps(contenu), encoding="utf-8")

    def test_cles_et_format(self) -> None:
        versions = outils.charger()
        self.assertEqual(set(versions), CLES)
        for cle, version in versions.items():
            self.assertRegex(version, r"^\d+\.\d+\.\d+$", cle)

    def test_charger_lit_le_chemin_donne(self) -> None:
        self.ecrire(valides())
        self.assertEqual(outils.charger(self.chemin), valides())

    def test_charger_refuse_cle_manquante(self) -> None:
        versions = valides()
        del versions["arduino-cli"]
        self.ecrire(versions)
        with self.assertRaises(ValueError) as ctx:
            outils.charger(self.chemin)
        self.assertIn("arduino-cli", str(ctx.exception))

    def test_charger_refuse_cle_inconnue(self) -> None:
        self.ecrire(valides(**{"arduino-ide": "2.3.6"}))
        with self.assertRaises(ValueError) as ctx:
            outils.charger(self.chemin)
        self.assertIn("arduino-ide", str(ctx.exception))

    def test_charger_refuse_plage(self) -> None:
        for plage in ("^20.0.0", "~20.0.0", ">=20.0.0", "20", "20.0", "20.0.0-rc1", " 20.0.0"):
            with self.subTest(plage=plage):
                self.ecrire(valides(ststm32=plage))
                with self.assertRaises(ValueError) as ctx:
                    outils.charger(self.chemin)
                self.assertIn("ststm32", str(ctx.exception))

    def test_charger_refuse_valeur_non_texte(self) -> None:
        self.ecrire(valides(ststm32=20))
        with self.assertRaises(ValueError):
            outils.charger(self.chemin)

    def test_charger_refuse_autre_chose_qu_un_objet(self) -> None:
        self.chemin.write_text("[]", encoding="utf-8")
        with self.assertRaises(ValueError):
            outils.charger(self.chemin)

    def test_charger_refuse_json_invalide(self) -> None:
        self.chemin.write_text("{", encoding="utf-8")
        with self.assertRaises(ValueError):
            outils.charger(self.chemin)


class FrameworkTest(unittest.TestCase):
    def test_coeur_du_framework(self) -> None:
        self.assertEqual(outils.coeur_du_framework("4.30100.0"), (3, 1, 0))
        self.assertEqual(outils.coeur_du_framework("4.21200.0"), (2, 12, 0))
        self.assertEqual(outils.coeur_du_framework("4.20600.231001"), (2, 6, 0))
        self.assertEqual(outils.coeur_du_framework("4.30102.0"), (3, 1, 2))

    def test_coeur_du_framework_refuse_autre_forme(self) -> None:
        for version in ("3.30100.0", "4.30100", "4.x.0", "^4.30100.0"):
            with self.subTest(version=version), self.assertRaises(ValueError):
                outils.coeur_du_framework(version)

    def test_framework_egal(self) -> None:
        self.assertIsNone(outils.ecart_framework(valides()))

    def test_framework_plus_ancien_avertit(self) -> None:
        message = outils.ecart_framework(
            valides(**{"framework-arduinoststm32": "4.30000.0", "stm32duino": "3.1.0"})
        )
        self.assertIsNotNone(message)
        self.assertIn("3.0.0", message)
        self.assertIn("3.1.0", message)

    def test_framework_plus_recent_echoue(self) -> None:
        versions = valides(**{"framework-arduinoststm32": "4.30101.0", "stm32duino": "3.1.0"})
        with self.assertRaises(ValueError):
            outils.ecart_framework(versions)

    def test_framework_du_depot_pas_plus_recent(self) -> None:
        # Q2: an older PlatformIO framework is tolerated (a warning in CI), a
        # newer one is not.
        outils.ecart_framework(outils.charger())


class VerifierTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.chemin = Path(self._tmp.name) / "outils.json"

    def verifier(self, versions: dict) -> tuple[int, str]:
        self.chemin.write_text(json.dumps(versions), encoding="utf-8")
        with tempfile.TemporaryFile("w+") as sortie:
            code = outils.main(["verifier", "--fichier", str(self.chemin)], sortie=sortie)
            sortie.seek(0)
            return code, sortie.read()

    def test_verifier_egal(self) -> None:
        self.assertEqual(self.verifier(valides()), (0, ""))

    def test_verifier_plus_ancien(self) -> None:
        code, texte = self.verifier(valides(**{"framework-arduinoststm32": "4.30000.0"}))
        self.assertEqual(code, 0)
        self.assertTrue(texte.startswith("::warning::"), texte)
        self.assertIn("3.0.0", texte)

    def test_verifier_plus_recent(self) -> None:
        code, texte = self.verifier(valides(**{"framework-arduinoststm32": "4.30101.0"}))
        self.assertEqual(code, 1)
        self.assertTrue(texte.startswith("::error::"), texte)

    def test_verifier_invalide(self) -> None:
        code, texte = self.verifier(valides(ststm32="^20.0.0"))
        self.assertEqual(code, 1)
        self.assertTrue(texte.startswith("::error::"), texte)


class FichiersDuDepotTest(unittest.TestCase):
    """The files of the library that name a tool version agree with outils.json."""

    def setUp(self) -> None:
        self.versions = outils.charger()

    def test_requirements(self) -> None:
        lignes = (ROOT / "requirements.txt").read_text(encoding="utf-8").splitlines()
        trouvees = [ligne.strip() for ligne in lignes if ligne.startswith("platformio==")]
        self.assertEqual(trouvees, ["platformio==" + self.versions["platformio-core"]])

    def test_platformio_ini_exact(self) -> None:
        texte = (ROOT / "platformio.ini").read_text(encoding="utf-8")
        lignes = [ligne.strip() for ligne in texte.splitlines()]
        attendues = (
            "platform = ststm32@" + self.versions["ststm32"],
            "platformio/framework-arduinoststm32@" + self.versions["framework-arduinoststm32"],
            "stm32duino/STM32duinoBLE@" + self.versions["STM32duinoBLE"],
        )
        for attendue in attendues:
            self.assertEqual(lignes.count(attendue), 1, attendue)
        for paquet in ("ststm32@", "framework-arduinoststm32@", "STM32duinoBLE@"):
            for ligne in lignes:
                if paquet in ligne and not ligne.startswith(";"):
                    self.assertNotRegex(ligne, r"[\^~<>*]", f"a range in platformio.ini: {ligne}")

    def test_core_de_l_archive(self) -> None:
        archive = load("build_examples_archive", "build-examples-archive.py")
        self.assertEqual(archive.CORE_VERSION, self.versions["stm32duino"])

    def test_outils_json_compile_tout(self) -> None:
        # A tool version change compiles every example.
        concernes = load("exemples_concernes", "exemples-concernes.py")
        self.assertTrue(concernes.selectionner(["outils.json"], ROOT)["tout"])


if __name__ == "__main__":
    unittest.main()
