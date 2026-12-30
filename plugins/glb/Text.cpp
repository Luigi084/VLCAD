#include "Text.h"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace glb {
namespace {

int language = 1;

// Français (texte d'origine), anglais, allemand, espagnol, italien.
const char* const kTexts[][5] = {
    {"Impossible de lire le fichier : %1", "Cannot read the file: %1", "Datei kann nicht gelesen werden: %1", "No se puede leer el archivo: %1", "Impossibile leggere il file: %1"},
    {"Impossible d'écrire le fichier : %1", "Cannot write the file: %1", "Datei kann nicht geschrieben werden: %1", "No se puede escribir el archivo: %1", "Impossibile scrivere il file: %1"},
    {"Données reçues de VLCAD illisibles.", "Unreadable data received from VLCAD.", "Von VLCAD erhaltene Daten nicht lesbar.", "Datos recibidos de VLCAD ilegibles.", "Dati ricevuti da VLCAD illeggibili."},
    {"Aucune géométrie à exporter.", "No geometry to export.", "Keine Geometrie zum Exportieren.", "No hay geometría que exportar.", "Nessuna geometria da esportare."},
    {"Modèle trop gros pour un fichier GLB (4 Go au plus).", "Model too large for a GLB file (4 GB at most).", "Modell zu groß für eine GLB-Datei (höchstens 4 GB).", "Modelo demasiado grande para un archivo GLB (4 GB como máximo).", "Modello troppo grande per un file GLB (massimo 4 GB)."}
};

} // namespace

void setLanguage(const std::string& code) {
    const char* const codes[] = {"fr", "en", "de", "es", "it"};
    const auto it = std::find(std::begin(codes), std::end(codes), code.substr(0, 2));
    language = it == std::end(codes) ? 1 : int(it - std::begin(codes));
}

std::string tr(const char* fr) {
    for (const auto& row : kTexts)
        if (std::strcmp(row[0], fr) == 0) return row[language];
    return fr;
}

std::string trf(const char* fr, std::initializer_list<std::string> args) {
    const std::string s = tr(fr);
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 1 < s.size() && s[i + 1] >= '1' && size_t(s[i + 1] - '1') < args.size()) out += args.begin()[s[++i] - '1'];
        else out += s[i];
    }
    return out;
}

} // namespace glb
