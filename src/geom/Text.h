#pragma once
#include <functional>
#include <initializer_list>
#include <string>

// Messages de la géométrie (erreurs, mesures) dans la langue de l'interface, sans dépendre de Qt :
// l'application enregistre sa fonction de traduction au démarrage. Sans elle (tests), texte français d'origine.
namespace cao::geom {

using Translator = std::function<std::string(const char*)>;
void setTranslator(Translator t);

// Marque un texte à traduire au moment de l'affichage (tableaux, fonctions qui rendent un const char*) :
// tr(texte) ou, dans l'interface, vt(texte).
#define GT_NOOP(s) s

// Texte traduit.
std::string tr(const char* fr);
// Texte traduit puis %1, %2… remplacés par les valeurs (dans l'ordre).
std::string trf(const char* fr, std::initializer_list<std::string> args);

} // namespace cao::geom
