#pragma once
#include <initializer_list>
#include <string>

namespace forza {

// Langue des messages : fr, en, de, es, it (anglais pour toute autre).
void setLanguage(const std::string& code);
std::string tr(const char* fr);
// Texte traduit puis %1, %2… remplacés par les valeurs.
std::string trf(const char* fr, std::initializer_list<std::string> args);

} // namespace forza
