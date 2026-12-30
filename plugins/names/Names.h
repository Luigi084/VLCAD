#pragma once
#include <string>
#include <vector>

namespace names {

// Traduit des noms de pièces et de sous-ensembles (« wingMirrorR_a » -> « Rétroviseur droit »), hors ligne, d'après un
// dictionnaire. language : fr, en, de, es, it (anglais sinon). Un nom sans mot connu reste tel quel ; les mots inconnus, les
// références et les numéros d'un nom traduit sont gardés à la fin.
std::vector<std::string> translate(const std::vector<std::string>& names, const std::string& language);

} // namespace names
