#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace forza {

// Décompression LZX avec le découpage de XMemCompress (méthode zip 21 des jeux Forza) : suite de blocs
// « 0xFF, taille décompressée (16 bits, gros-boutiste), taille compressée » ou « taille compressée » seule (32 Kio
// décompressés). windowBits : taille de fenêtre (15 à 21), absente du fichier : l'appelant essaie et vérifie le CRC.
// Faux si les données sont invalides ; ne lit ni n'écrit jamais hors des tampons.
bool lzxDecompress(std::string_view in, size_t expectedSize, int windowBits, std::string& out);

} // namespace forza
