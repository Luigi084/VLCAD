#pragma once
#include <QString>

namespace cao::ai {

// Coffre des secrets (clés API, mots de passe) : Gestionnaire d'identification sous Windows, Trousseau sous macOS.
// Linux et autres : fichier de configuration réservé au compte de l'utilisateur (droits 600), non chiffré.
// Jamais dans les projets ni dans les réglages ordinaires.
bool storeSecret(const QString& key, const QString& value, QString* error = nullptr);
QString loadSecret(const QString& key);
void deleteSecret(const QString& key);
// « Gestionnaire d'identification Windows », « Trousseau macOS », « fichier protégé … ».
QString secretBackendName();

} // namespace cao::ai
