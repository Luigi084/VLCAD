# Bibliothèques tierces utilisées par VLCAD

Les versions compilées de VLCAD contiennent les bibliothèques suivantes, sous forme de
bibliothèques dynamiques (DLL / .so) séparées. Elles restent sous leur licence d'origine ;
elles peuvent être remplacées par une autre version compatible.

| Bibliothèque | Licence | Site |
|---|---|---|
| Qt 6 (Core, Gui, Widgets, Network, OpenGL) | LGPL v3 | https://www.qt.io — sources : https://download.qt.io/official_releases/qt/ |
| Open CASCADE Technology (OCCT) | LGPL v2.1 avec exception Open CASCADE | https://dev.opencascade.org — sources : https://github.com/Open-Cascade-SAS/OCCT |
| FreeType | FreeType License (FTL) | https://freetype.org |
| HarfBuzz | MIT (« Old MIT ») | https://harfbuzz.github.io |
| ICU | Unicode License | https://icu.unicode.org |
| zlib | zlib | https://zlib.net |
| libpng | libpng License | http://www.libpng.org |
| libjpeg-turbo | IJG / BSD-3-Clause / zlib | https://libjpeg-turbo.org |
| PCRE2 | BSD-3-Clause avec exception | https://www.pcre.org |
| double-conversion, Brotli, Zstandard, bzip2, md4c | BSD / MIT | (dépendances de Qt) |
| Runtime Microsoft Visual C++ (Windows) | Licence redistribuable Microsoft | https://visualstudio.microsoft.com |

Textes complets des licences LGPL : https://www.gnu.org/licenses/lgpl-3.0.html et
https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html. Exception Open CASCADE :
https://dev.opencascade.org/resources/licensing

Les versions exactes sont celles fournies par vcpkg (Windows) ou par la distribution utilisée
pour compiler l'AppImage (Linux, Ubuntu 24.04 pour les versions publiées).
