#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read and check outils.json, the single source of the Arduino tool versions.

outils.json, at the root of the repository, names the exact version of each
tool used to build the library: PlatformIO Core, the ststm32 platform, the
PlatformIO framework-arduinoststm32 package, the STM32duino core installed by
arduino-cli, STM32duinoBLE and arduino-cli. The files of the library that name
one of them must agree with it (scripts/tests/test_outils.py and
test_workflow_versions.py), and the downstream repositories read it at the tag
of the library.

The PlatformIO framework packages the STM32duino core under another number:
framework-arduinoststm32 4.(MAJ*10000 + MIN*100 + PATCH).<suffix> is the core
MAJ.MIN.PATCH. The framework may lag behind the core (a new core reaches the
PlatformIO registry later): `verifier` then prints a GitHub Actions warning and
succeeds. A framework newer than the core fails.

Usage:

    python3 scripts/outils.py verifier [--fichier outils.json]

Exit code 0 when the file is valid (with a ::warning:: line when the framework
is older than the core), 1 when it is invalid or the framework is newer.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import TextIO

RACINE = Path(__file__).resolve().parent.parent
CLES = (
    "platformio-core",
    "ststm32",
    "framework-arduinoststm32",
    "stm32duino",
    "STM32duinoBLE",
    "arduino-cli",
)
VERSION = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+")
FRAMEWORK = re.compile(r"4\.([0-9]+)\.[0-9]+")


def charger(chemin: Path = RACINE / "outils.json") -> dict[str, str]:
    """The versions of outils.json, checked: every key, each an exact X.Y.Z."""
    try:
        versions = json.loads(Path(chemin).read_text(encoding="utf-8"))
    except json.JSONDecodeError as erreur:
        raise ValueError(f"{chemin}: invalid JSON: {erreur}") from erreur
    if not isinstance(versions, dict):
        raise ValueError(f"{chemin}: expected a JSON object")
    manquantes = [cle for cle in CLES if cle not in versions]
    if manquantes:
        raise ValueError(f"{chemin}: missing keys {', '.join(manquantes)}")
    inconnues = sorted(set(versions) - set(CLES))
    if inconnues:
        raise ValueError(f"{chemin}: unknown keys {', '.join(inconnues)}")
    for cle in CLES:
        valeur = versions[cle]
        if not isinstance(valeur, str) or not VERSION.fullmatch(valeur):
            raise ValueError(f"{chemin}: {cle} must be an exact X.Y.Z version, got {valeur!r}")
    return {cle: versions[cle] for cle in CLES}


def coeur_du_framework(version: str) -> tuple[int, int, int]:
    """The STM32duino core packaged by a framework-arduinoststm32 version."""
    trouve = FRAMEWORK.fullmatch(version)
    if not trouve:
        raise ValueError(f"framework-arduinoststm32 {version!r} is not 4.<core>.<suffix>")
    nombre = int(trouve.group(1))
    return nombre // 10000, nombre // 100 % 100, nombre % 100


def _texte(version: tuple[int, ...]) -> str:
    return ".".join(str(n) for n in version)


def ecart_framework(versions: dict[str, str]) -> str | None:
    """None when the framework packages the core of `stm32duino`.

    A message when it packages an older core (tolerated), ValueError when it
    packages a newer one.
    """
    framework = versions["framework-arduinoststm32"]
    coeur = coeur_du_framework(framework)
    attendu = tuple(int(n) for n in versions["stm32duino"].split("."))
    if coeur == attendu:
        return None
    detail = (
        f"framework-arduinoststm32 {framework} packages STM32duino {_texte(coeur)}, "
        f"stm32duino is {_texte(attendu)}"
    )
    if coeur > attendu:
        raise ValueError(f"{detail}: the PlatformIO framework must not be newer than the core")
    return (
        f"{detail}: PlatformIO (make build, the Codespace) builds with an older core than "
        "arduino-cli and the Arduino IDE until the registry has the new framework"
    )


def verifier(chemin: Path, sortie: TextIO) -> int:
    try:
        message = ecart_framework(charger(chemin))
    except (OSError, ValueError) as erreur:
        print(f"::error::{erreur}", file=sortie)
        return 1
    if message:
        print(f"::warning::{message}", file=sortie)
    return 0


def main(argv: list[str] | None = None, sortie: TextIO = sys.stdout) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    commandes = parser.add_subparsers(dest="commande", required=True)
    commande = commandes.add_parser("verifier", help="check outils.json")
    commande.add_argument("--fichier", type=Path, default=RACINE / "outils.json")
    args = parser.parse_args(argv)
    return verifier(args.fichier, sortie)


if __name__ == "__main__":
    sys.exit(main())
