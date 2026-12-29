#include "Text.h"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace forza {
namespace {

int language = 1;

// Français (texte d'origine), anglais, allemand, espagnol, italien.
const char* const kTexts[][5] = {
    {"%1 modèle(s) Forza non chargé(s) : %2.", "%1 Forza model(s) not loaded: %2.", "%1 Forza-Modell(e) nicht geladen: %2.", "%1 modelo(s) de Forza no cargado(s): %2.", "%1 modello/i Forza non caricato/i: %2."},
    {"Assemblage de la voiture illisible (%1) : pièces de l'archive chargées sans lui.", "Car assembly unreadable (%1): the parts in the archive were loaded without it.", "Baugruppe des Autos nicht lesbar (%1): Teile des Archivs ohne sie geladen.", "Ensamblaje del coche ilegible (%1): piezas del archivo cargadas sin él.", "Assieme dell'auto illeggibile (%1): parti dell'archivio caricate senza di esso."},
    {"Aucune géométrie à afficher dans ce fichier Forza.", "No geometry to display in this Forza file.", "Keine anzeigbare Geometrie in dieser Forza-Datei.", "No hay geometría que mostrar en este archivo de Forza.", "Nessuna geometria da visualizzare in questo file Forza."},
    {"Cette archive zip ne contient pas de modèle Forza lisible (.carbin ou .modelbin, jeux Forza à partir de 2013).", "This zip archive contains no readable Forza model (.carbin or .modelbin, Forza games from 2013 onwards).", "Dieses Zip-Archiv enthält kein lesbares Forza-Modell (.carbin oder .modelbin, Forza-Spiele ab 2013).", "Este archivo zip no contiene ningún modelo de Forza legible (.carbin o .modelbin, juegos Forza a partir de 2013).", "Questo archivio zip non contiene modelli Forza leggibili (.carbin o .modelbin, giochi Forza dal 2013 in poi)."},
    {"Fichier Forza illisible : %1.", "Unreadable Forza file: %1.", "Forza-Datei nicht lesbar: %1.", "Archivo de Forza ilegible: %1.", "File Forza illeggibile: %1."},
    {"ce n'est pas un modèle ForzaTech", "not a ForzaTech model", "kein ForzaTech-Modell", "no es un modelo ForzaTech", "non è un modello ForzaTech"},
    {"chemin invalide : %1", "invalid path: %1", "ungültiger Pfad: %1", "ruta no válida: %1", "percorso non valido: %1"},
    {"coordonnées invalides", "invalid coordinates", "ungültige Koordinaten", "coordenadas no válidas", "coordinate non valide"},
    {"description des sommets invalide", "invalid vertex layout", "ungültige Vertexbeschreibung", "descripción de vértices no válida", "descrizione dei vertici non valida"},
    {"données tronquées", "truncated data", "abgeschnittene Daten", "datos truncados", "dati troncati"},
    {"fichier introuvable : %1", "file not found: %1", "Datei nicht gefunden: %1", "archivo no encontrado: %1", "file non trovato: %1"},
    {"format de sommet inconnu (%1)", "unknown vertex format (%1)", "unbekanntes Vertexformat (%1)", "formato de vértice desconocido (%1)", "formato dei vertici sconosciuto (%1)"},
    {"indices de triangles invalides", "invalid triangle indices", "ungültige Dreiecksindizes", "índices de triángulos no válidos", "indici dei triangoli non validi"},
    {"position des sommets introuvable", "vertex positions not found", "Vertexpositionen nicht gefunden", "posición de los vértices no encontrada", "posizione dei vertici non trovata"},
    {"squelette invalide", "invalid skeleton", "ungültiges Skelett", "esqueleto no válido", "scheletro non valido"},
    {"tampon de sommets introuvable", "vertex buffer not found", "Vertexpuffer nicht gefunden", "búfer de vértices no encontrado", "buffer dei vertici non trovato"},
    {"tampon sans identifiant", "buffer without identifier", "Puffer ohne Kennung", "búfer sin identificador", "buffer senza identificatore"},
    {"version de .carbin inconnue (%1)", "unknown .carbin version (%1)", "unbekannte .carbin-Version (%1)", "versión de .carbin desconocida (%1)", "versione di .carbin sconosciuta (%1)"},
    {"« %1 » est chiffré dans l'archive : lecture impossible.", "“%1” is encrypted in the archive: it cannot be read.", "„%1“ ist im Archiv verschlüsselt: Lesen nicht möglich.", "«%1» está cifrado en el archivo: no se puede leer.", "«%1» è cifrato nell'archivio: lettura impossibile."},
    {"Impossible de lire le fichier : %1", "Cannot read the file: %1", "Datei kann nicht gelesen werden: %1", "No se puede leer el archivo: %1", "Impossibile leggere il file: %1"},
    {"Archive zip invalide.", "Invalid zip archive.", "Ungültiges Zip-Archiv.", "Archivo zip no válido.", "Archivio zip non valido."},
    {"Données compressées invalides dans « %1 ».", "Invalid compressed data in “%1”.", "Ungültige komprimierte Daten in „%1“.", "Datos comprimidos no válidos en «%1».", "Dati compressi non validi in «%1»."},
    {"Méthode de compression zip non prise en charge pour « %1 ».", "Unsupported zip compression method for “%1”.", "Nicht unterstützte Zip-Kompression für „%1“.", "Método de compresión zip no compatible para «%1».", "Metodo di compressione zip non supportato per «%1»."},
    {"Impossible d'écrire le fichier : %1", "Cannot write the file: %1", "Datei kann nicht geschrieben werden: %1", "No se puede escribir el archivo: %1", "Impossibile scrivere il file: %1"}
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

} // namespace forza
