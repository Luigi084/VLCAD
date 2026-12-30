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
    {"Fichier glTF illisible ou abîmé.", "Unreadable or damaged glTF file.", "glTF-Datei nicht lesbar oder beschädigt.", "Archivo glTF ilegible o dañado.", "File glTF illeggibile o danneggiato."},
    {"Version de glTF non lue (%1) : seule la 2.0 l'est.", "glTF version not supported (%1): only 2.0 is.", "glTF-Version nicht unterstützt (%1): nur 2.0.", "Versión de glTF no admitida (%1): solo la 2.0.", "Versione di glTF non supportata (%1): solo la 2.0."},
    {"Fichier compressé (%1), non lu : ouvrez-le dans Blender et réexportez-le sans compression.", "Compressed file (%1), not supported: open it in Blender and export it again without compression.", "Komprimierte Datei (%1), nicht unterstützt: in Blender öffnen und ohne Komprimierung erneut exportieren.", "Archivo comprimido (%1), no admitido: ábralo en Blender y vuelva a exportarlo sin compresión.", "File compresso (%1), non supportato: aprirlo in Blender ed esportarlo di nuovo senza compressione."},
    {"Fichier « %1 » introuvable à côté du .gltf.", "File \"%1\" not found next to the .gltf.", "Datei „%1“ nicht neben der .gltf gefunden.", "No se encuentra el archivo «%1» junto al .gltf.", "File «%1» non trovato accanto al .gltf."},
    {"Aucune géométrie dans ce fichier glTF.", "No geometry in this glTF file.", "Keine Geometrie in dieser glTF-Datei.", "No hay geometría en este archivo glTF.", "Nessuna geometria in questo file glTF."},
    {"Données glTF « sparse » non lues.", "glTF \"sparse\" data not supported.", "glTF-„sparse“-Daten nicht unterstützt.", "Datos glTF «sparse» no admitidos.", "Dati glTF «sparse» non supportati."},
    {"Textures non chargées : couleurs et matières seulement.", "Textures not loaded: colours and materials only.", "Texturen nicht geladen: nur Farben und Materialien.", "Texturas no cargadas: solo colores y materiales.", "Texture non caricate: solo colori e materiali."},
    {"Personnage articulé : affiché dans sa pose de départ.", "Rigged model: shown in its rest pose.", "Modell mit Skelett: in der Ausgangspose angezeigt.", "Modelo articulado: se muestra en su pose inicial.", "Modello articolato: mostrato nella posa iniziale."},
    {"Points et lignes ignorés.", "Points and lines ignored.", "Punkte und Linien ignoriert.", "Puntos y líneas ignorados.", "Punti e linee ignorati."},
    {"Objet", "Object", "Objekt", "Objeto", "Oggetto"},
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
