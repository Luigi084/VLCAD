# Plugin Traduction de l'arborescence

**Outils > Traduire l'arborescence** renomme en un clic toutes les pièces et tous les sous-ensembles dans la langue de
VLCAD ; Ctrl+Z annule. / *Renames all parts and subassemblies to VLCAD's language in one click.* Demande VLCAD beta 0.18 ou plus récent.

- `wingMirrorR_a` → « Rétroviseur droit », `HON_caliperLF_005` → « Étrier de frein avant gauche HON 005 ».
- Français, anglais, allemand, espagnol, italien ; les noms de départ peuvent être dans l'une de ces langues.
- Hors ligne : dictionnaire automobile et mécanique intégré ([Dictionary.cpp](Dictionary.cpp)), une notion par ligne.
- Un nom sans aucun mot connu ne change pas. Dans les autres, mots inconnus, références et numéros passent à la fin.

Un mot manque ? Ajoutez une ligne au dictionnaire. Licence : GNU GPL v3 ou ultérieure, comme VLCAD.
