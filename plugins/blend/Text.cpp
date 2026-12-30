#include "Text.h"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace blend {
namespace {

int language = 1;

// Français (texte d'origine), anglais, allemand, espagnol, italien.
const char* const kTexts[][5] = {
    {"Impossible de lire le fichier : %1", "Cannot read the file: %1", "Datei kann nicht gelesen werden: %1", "No se puede leer el archivo: %1", "Impossibile leggere il file: %1"},
    {"Impossible d'écrire le fichier : %1", "Cannot write the file: %1", "Datei kann nicht geschrieben werden: %1", "No se puede escribir el archivo: %1", "Impossibile scrivere il file: %1"},
    {"Données reçues de VLCAD illisibles.", "Unreadable data received from VLCAD.", "Von VLCAD erhaltene Daten nicht lesbar.", "Datos recibidos de VLCAD ilegibles.", "Dati ricevuti da VLCAD illeggibili."},
    {"Aucune géométrie à exporter.", "No geometry to export.", "Keine Geometrie zum Exportieren.", "No hay geometría que exportar.", "Nessuna geometria da esportare."},
    {"Modèle trop gros pour un fichier Blender.", "Model too large for a Blender file.", "Modell zu groß für eine Blender-Datei.", "Modelo demasiado grande para un archivo de Blender.", "Modello troppo grande per un file di Blender."},
    {"Ce n'est pas un fichier Blender.", "This is not a Blender file.", "Das ist keine Blender-Datei.", "No es un archivo de Blender.", "Non è un file di Blender."},
    {"Fichier Blender abîmé ou d'une version inconnue (%1).", "Damaged Blender file or unknown version (%1).", "Beschädigte Blender-Datei oder unbekannte Version (%1).", "Archivo de Blender dañado o de versión desconocida (%1).", "File di Blender danneggiato o di versione sconosciuta (%1)."},
    {"Fichier compressé illisible.", "Unreadable compressed file.", "Komprimierte Datei nicht lesbar.", "Archivo comprimido ilegible.", "File compresso illeggibile."},
    {"Aucun objet maillé visible dans ce fichier Blender.", "No visible mesh object in this Blender file.", "Kein sichtbares Netzobjekt in dieser Blender-Datei.", "Ningún objeto de malla visible en este archivo de Blender.", "Nessun oggetto mesh visibile in questo file di Blender."},
    {"Fichier sans unité : 1 unité Blender = 1 mm.", "File without units: 1 Blender unit = 1 mm.", "Datei ohne Einheit: 1 Blender-Einheit = 1 mm.", "Archivo sin unidad: 1 unidad de Blender = 1 mm.", "File senza unità: 1 unità di Blender = 1 mm."},
    {"Modificateurs non appliqués (appliquez-les dans Blender pour les voir) : %1.", "Modifiers not applied (apply them in Blender to see them): %1.", "Nicht angewendete Modifikatoren (in Blender anwenden, um sie zu sehen): %1.", "Modificadores no aplicados (aplíquelos en Blender para verlos): %1.", "Modificatori non applicati (applicarli in Blender per vederli): %1."},
    {"Objets masqués ignorés : %1.", "Hidden objects ignored: %1.", "Ausgeblendete Objekte ignoriert: %1.", "Objetos ocultos ignorados: %1.", "Oggetti nascosti ignorati: %1."},
    {"Courbes, textes et surfaces non convertis (à convertir en maillage dans Blender) : %1.", "Curves, texts and surfaces not converted (convert them to meshes in Blender): %1.", "Kurven, Texte und Flächen nicht umgewandelt (in Blender in Netze umwandeln): %1.", "Curvas, textos y superficies no convertidos (conviértalos en malla en Blender): %1.", "Curve, testi e superfici non convertiti (convertirli in mesh in Blender): %1."},
    {"Position approximative (contrainte ou parent spécial) : %1.", "Approximate position (constraint or special parent): %1.", "Ungefähre Position (Constraint oder besonderes Elternobjekt): %1.", "Posición aproximada (restricción o padre especial): %1.", "Posizione approssimativa (vincolo o genitore speciale): %1."},
    {"Maillages illisibles ignorés : %1.", "Unreadable meshes ignored: %1.", "Nicht lesbare Netze ignoriert: %1.", "Mallas ilegibles ignoradas: %1.", "Mesh illeggibili ignorate: %1."}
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

} // namespace blend
