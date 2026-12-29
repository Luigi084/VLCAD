# IA personnalisée : connexion de VLCAD à votre serveur d'IA

VLCAD beta 0.17 implémente le **protocole « VLCAD ↔ IA locale personnalisée » version 1**, dans sa révision 9 :
connexion par identifiant et mot de passe, `assistant.thinking`, `reasoning_limit`, numéros `seq` avec des trous,
`user.message` avec `request_id`, vision des captures, `context.summary` (révisions 1 à 5), file d'attente
`turn.queued` / `turn.dequeued` avec `reason` (révisions 5 et 6), modification d'un message `message.edit` et
`conversation.truncated` (révision 7), `display_name` (révision 8), compléments `message.complement` et
`user.complement` (révision 9).
Ce document dit comment s'en servir et ce que VLCAD envoie exactement, pour le développement du serveur.

## Utilisation

1. **Outils > Réglages de l'assistant IA…**, fournisseur **IA personnalisée**.
2. **Adresse du serveur** :
   - `https://ia.mondomaine.fr` ;
   - `https://mondomaine.fr:8443` ;
   - `https://mondomaine.fr/ia` ;
   - en réseau local seulement : `http://192.168.1.106:8000`.
3. **Identifiant**, **Mot de passe**, puis **Se connecter**. Le serveur délivre un jeton propre à ce poste
   (« VLCAD – nom du PC » dans « Mes appareils »). Le mot de passe est oublié aussitôt.
4. **Tester la connexion** affiche « Connecté en tant que … — modèle … ».
5. **OK**, puis **Outils > Assistant IA** (Ctrl+Maj+I). Le panneau se connecte seul et affiche son état en
   permanence : Connecté / Reconnexion… (tentative n) / Hors ligne / Session expirée.

Dans le panneau :

- **Envoyer** (Ctrl+Entrée), **Arrêter** (annule le tour sur le serveur).
- **Compléter** (même bouton, pendant une réponse) : ajoute une précision sans arrêter l'assistant. Le complément
  s'affiche « en attente » au-dessus de la saisie, puis dans la conversation à l'endroit où le modèle l'a lu ; s'il
  n'a pas été lu (tour arrêté avant), il est marqué « non lu ».
- **modifier** (lien à côté de chacun de vos messages, hors tour en cours) : remet le texte dans la saisie ;
  **Envoyer** le remplace, efface la suite de la conversation et relance la réponse. Échap annule.
- File d'attente du serveur : « En attente : 2 demande(s) avant la vôtre… », ou « changement de modèle en cours ».
- L'état affiche le nom de l'utilisateur (`display_name`), sinon son identifiant.
- **Joindre…** : envoie un fichier au serveur avec la prochaine demande.
- **Historique…** : reprend une conversation enregistrée sur le serveur.
- **Nouvelle conversation**.
- Les fichiers produits par l'assistant proposent **Enregistrer sous…** et, pour STEP / STL / OBJ / 3MF,
  **Importer dans le document**.
- Les actions qui envoient des données hors du poste (export) demandent votre accord dans le panneau :
  **Autoriser**, **Refuser**, **Toujours autoriser cet outil pendant cette session**.
- Tout ce que l'assistant construit pendant un tour s'annule d'**un seul Ctrl+Z**.

## Sécurité

- **http:// vers une adresse publique est refusé.** http:// n'est accepté que vers 10/8, 172.16/12, 192.168/16,
  localhost, ::1, fc00::/7 et fe80::/10, avec le bandeau « Connexion non chiffrée (réseau local) ».
- Le certificat TLS est toujours vérifié. Une erreur de certificat affiche le message de Qt et ne connecte pas.
  Un certificat Let's Encrypt derrière Apache convient.
- **Jeton :**
  - rangé dans le Gestionnaire d'identification Windows, le Trousseau macOS ou, sous Linux, un fichier réservé
    au compte (droits 600) ;
  - envoyé seulement dans l'en-tête `Authorization: Bearer`, jamais dans l'URL ;
  - lié à l'adresse du serveur : changer d'adresse demande de se reconnecter.
- **Jeton refusé** (HTTP 401 ou fermeture 4001) : il est supprimé, sans reconnexion automatique. L'écran de
  connexion s'ouvre avec « Session expirée, reconnectez-vous ».
- **Journal de l'assistant** (case dans les réglages) :
  - fichier `assistant.log` dans le dossier de données de VLCAD ;
  - contient les messages échangés, sans le jeton, ni le mot de passe, ni le contenu des fichiers ;
  - 2 Mo au plus, puis une copie `.1`.

## Ce que VLCAD envoie

### `hello`

- `client` : `{ "name": "VLCAD", "version": "0.17.0", "os": "<système>", "locale": "fr-FR" }`.
- `tools` : 39 outils, déclarés à chaque connexion (§ 8.1).

| Outil | `effect` | Confirmation | Rôle |
|---|---|---|---|
| `vlcad_notice` | read | non | Mode d'emploi de VLCAD : repère, plans, sens des extrusions, méthode. À lire au début d'une conversation. |
| `describe_document` | read | non | Pièces numérotées, boîtes englobantes, volumes, matériaux, historique ; plans, axes et points de référence ; pièces fixes et contraintes d'assemblage avec leur état (bêta 0.2). |
| `describe_part` | read | non | Faces F1… et arêtes E1… d'une pièce, avec type, dimensions et coordonnées. |
| `plane_info` | read | non | Repère d'un plan (origine, normale, axes u et v). |
| `create_extrusion` | modify | non | Esquisse (rectangle, cercle, polygone, polygone régulier, oblong) puis extrusion : nouvelle pièce, ajout ou enlèvement ; fins borgne, à travers tout, plan milieu, jusqu'à un plan, jusqu'à une face (courbe comprise) ; 2e direction. |
| `create_revolution` | modify | non | Révolution d'un profil autour d'un axe du plan. |
| `create_sweep` | modify | non | Balayage (alpha 0.35) : chemin dans un plan (`line`, `polyline`, `arc`, `circle`, bout à bout) et profils dans le plan perpendiculaire au départ (origine = début du chemin, axe u = normale du plan du chemin) ; nouvelle pièce, ajout ou enlèvement. Profil plus large que le plus petit arc : refusé avec la raison. |
| `set_named_dimensions` | modify | non | Cotes nommées (alpha 0.35) : `set` [{`name`, `expression`}], `remove` [noms]. Les pièces liées sont recalculées ; boucle, cote inconnue ou échec : refusé, rien ne change. |
| `fillet_edges` / `chamfer_edges` | modify | non | Congé / chanfrein sur des arêtes. |
| `shell` | modify | non | Coque (alpha 0.34) : épaisseur, faces retirées `open_faces` (numéros F), matière vers l'extérieur facultative ; sans face, creux fermé. |
| `linear_pattern` / `circular_pattern` | modify | non | Répétition (alpha 0.34) de fonctions de l'historique (`features`, numéros de `describe_document`) : direction ou axe (`"X"`, axe de référence, `{"part", "edge"}`, `{"part", "face"}`), pas et nombre, 2e direction ; angle réparti ou entre copies. Copies toutes hors de la pièce : refusé, pièce inchangée. |
| `create_thread` | modify | non | Filetage (arbre) ou taraudage (trou) modélisé (bêta 0.5) : `part`, `face` (numéro F d'une face cylindrique) ; facultatifs `diameter`, `pitch` (défaut : désignation ISO proposée d'après le Ø de la face, pas gros), `length` ou `whole_length`, `left_hand`, `other_end`. Trou trop grand ou trop petit, longueur qui dépasse le cylindre : refusé avec la cote attendue. Délai 120 s. |
| `pattern_components` | modify | non | Répétition de composants (bêta 0.15) : copies des pièces `parts` (numéros), `type` linear (`direction`, `spacing`) ou circular (`axis`, `angle`, `equal_spacing`), `count` original compris, `reverse` ; copies nommées « nom (2) »…, géométrie partagée, non contraintes. Bêta 0.16 : répétition paramétrique (les copies suivent l'original) ; `pattern` (numéro, facultatif) modifie une répétition existante au lieu d'en créer une ; une copie ne peut pas servir de source. |
| `mirror` | modify | non | Symétrie (alpha 0.34) de fonctions (`features`) ou de toute la pièce (`whole_part`) par rapport à un plan. |
| `create_reference_plane` / `_axis` / `_point` | modify | non | Géométrie de référence. |
| `edit_feature` | modify | non | Modifie une fonction de l'historique (distance, angle, rayon…) et recalcule. Tient lieu de `set_parameter`. Depuis alpha 0.35, une valeur texte qui cite des cotes nommées (`"largeur / 2"`) lie le paramètre ; un nombre retire le lien. |
| `set_material`, `list_materials` | modify / read | non | Matériaux industriels (masse). |
| `modify_part`, `move_part` | modify | non | Renommer, masquer, supprimer, déplacer une pièce (ses contraintes d'assemblage suivent, bêta 0.2). |
| `measure`, `mass_properties` | read | non | Mesures ; volume, masse, centre de gravité. |
| `bill_of_materials` | read | non | Nomenclature (bêta 0.4) : pièces identiques regroupées (même géométrie et même matériau), quantité, matériau, masses unitaire et totale, encombrement, numéros des pièces ; options `group`, `include_hidden`. Délai 120 s. |
| `check_interferences` | read | non | Interférences (bêta 0.1) : volume commun de chaque paire de pièces visibles (ou `parts`), zone, pièces en contact, pièces non vérifiables (maillage). Délai 120 s. |
| `describe_drawing` | read | non | Mise en plan (bêta 0.14) : feuilles (format, échelle, cartouche), vues V1… (genre, centre et emprise en mm papier), cotes D1… avec leur valeur mesurée et leur tolérance, annotations N1…. Délai 120 s. |
| `drawing_view_points` | read | non | Points d'accroche d'une vue (P1… : sommets, centres de cercles avec Ø, milieux d'arêtes), point 3D de la pièce et position sur la feuille ; filtre `kind`. Délai 120 s. |
| `create_drawing_sheet` | modify | non | Nouvelle feuille : 3 vues européennes (ou la face seule, `three_views`), format (`paper` : A4, A4 paysage, A3…) et échelle (`scale` : 0.5, « 1:2 ») choisis pour que tout tienne ou imposés (débordement signalé), `bom`, `auto_dimensions`, cartouche `title` ; `bom_sheet` (bêta 0.16) : feuille de nomenclature seule (tableau de l'ensemble en colonnes, sans vue, colonnes et lignes en trop rendues). Délai 120 s. |
| `add_drawing_view` | modify | non | Vue standard (`direction`, `align_to` pour le rappel de projection), coupe (`parent`, `orientation`, `through` : point ; `angle` : coupe oblique, bêta 0.15), détail (`center`, `radius`, `magnify`), développé de tôle (`part`) ; posée à une place libre sauf `x`, `y` (feuille pleine signalée). Délai 120 s. |
| `add_drawing_dimension` | modify | non | Cote associative dans une vue : `kind` horizontal, vertical, aligned (2 points), diameter, radius (1 centre), angle (sommet + 2 points), chamfer (2 points), parallel (milieux de 2 arêtes droites parallèles, bêta 0.15), edge_point (milieu d'une arête droite puis un point : distance perpendiculaire à l'arête, bêta 0.16) ; points « P3 » ou [x, y, z] ; `tolerance` (symmetric, deviation, fit, limits), `text` (« <> » = valeur), `offset` ou `position`. Rend la valeur mesurée. Délai 120 s. |
| `add_drawing_annotation` | modify | non | Texte, bulle, état de surface, tolérance géométrique (`symbol`, valeur dans `text`, `datums`, `diameter`, `modifier`), référence (lettre suivante libre), soudure (`symbol`, `text`, `extra`, `other_side`, `all_around`, `field_weld`) ; toutes sauf le texte montrent un point d'une vue. Délai 120 s. |
| `edit_drawing` | modify | non | `item` sheet (format — vues réparties dans le nouveau cadre —, échelle, nomenclature, cartouche, suppression), view (place, cotation automatique, arêtes cachées, agrandissement, côté de coupe, suppression avec ses coupes, détails et cotes), dimension (tolérance, texte, déplacement, suppression), annotation (texte, références, déplacement, suppression). Délai 120 s. |
| `get_selection` | read | non | Pièces sélectionnées (`P2`) et face cliquée (`P2.F5`, type, Ø). |
| `capture_view` | read | non | PNG de la vue 3D (1024 px au plus) envoyé par `POST /files` avec `conversation_id` : `{ "file_id", "width", "height", "format": "png" }`. Le serveur repère ce `file_id` et le montre au modèle (`voir_image`). |
| `import_file` | modify | non | Télécharge `file_id`, vérifie le SHA-256, importe STEP / STP / STL / OBJ / 3MF. `as` : `new_body` seulement (VLCAD n'a qu'un document par fenêtre). |
| `export_file` | file | **oui** | STEP ou STL des pièces visibles (ou de `parts`), envoyé par `POST /files` : `{ "file_id", "name", "size", "parts" }`. |

Les schémas restent dans le sous-ensemble du § 8.1. Le paramètre `plane` est déclaré sans `type`, car il accepte
une chaîne (« Dessus ») ou un objet (`{"part": 1, "face": 3}`).

### `context`, à chaque `message.send` (8 Kio au plus)

- `document` : `name` (nom seul, jamais le chemin), `modified`, `units: "mm"`, `kind` (`part` ou `assembly`),
  `solids`, `features`, `bbox_mm`, `material` (si toutes les pièces ont le même).
- `selection` : `[{ "ref": "P1", "kind": "part", "part": 1, "label": "Bloc" }, { "ref": "P1.F5", "kind": "face/cylinder", "part": 1, "face": 5, "label": "Face F5 cylindrique Ø10 de « Bloc »" }]`.
- `active_mode` : `part_design` ou `sketch`.
- `app` : `{ "name": "VLCAD", "version": "0.17.0" }`.
- **`summary`** (§ 7.5, révision 4) : le texte lisible de `describe_document`, raccourci au besoin, que le serveur
  transmet au modèle. L'assistant « voit » ainsi les pièces sans appeler d'outil.

### Résultats d'outils

- Succès : `content: { "text": "<résultat lisible>" }`, avec `summary` sur une ligne.
- Contenu au-delà de `max_tool_result_bytes` : tronqué proprement, avec `"truncated": true`.
- Échecs :
  - `invalid_arguments` : schéma non respecté, détail du champ en cause ;
  - `invalid_reference` : pièce ou fichier inexistant ;
  - `geometry_error` : échec OpenCASCADE ;
  - `unknown_tool` : avec la liste des outils disponibles ;
  - `user_denied`, `cancelled`, `timeout`, `io_error`, `not_supported`, `no_document`, `internal_error`.
- Un ajout ou un enlèvement qui ne change pas le volume (souvent le mauvais sens) est **refusé**, avec le conseil
  `reverse: true`, pour que le modèle se corrige au lieu de croire la pièce modifiée.

## Choix d'implémentation

- **Client WebSocket intégré** (RFC 6455, sur la même pile TLS que le HTTPS), sans dépendre de Qt WebSockets.
  Rien de plus à installer ni à déployer.
- **Ping** toutes les `ping_interval_s`. Connexion perdue après 3 intervalles sans rien recevoir.
- **Reconnexion** : 1, 2, 4, 8, 16 puis 30 s (± 20 %). Après la reconnexion, `hello` puis `conversation.resume`
  avec le dernier `seq` traité.
- **Rejeu** : un `tool.call` rejoué n'est jamais exécuté. Les `seq` peuvent avoir des trous (fragments fusionnés).
- **`user.message`** : affiché au rejeu (questions de l'utilisateur dans une conversation reprise). En direct, il est
  ignoré pour le tour lancé par le panneau (même `turn_id` que ce tour, ou `request_id` de son `message.send`). Il est affiché s'il vient d'un autre
  appareil ou de l'interface web.
- **`conversation.truncated`** (révision 7) : VLCAD retient, pour chaque événement numéroté, la position du texte
  affiché à partir de lui, et efface tout ce qui vient d'un `seq` ≥ `from_seq`. Si `from_seq` est `null`, il prend le
  premier `seq` connu du tour `from_turn_id` ; s'il n'en connaît aucun, rien n'est effacé. Une modification refusée
  (`not_found`, `turn_in_progress`, `bad_request`) remet le texte dans la saisie.
- **`message.edit`** : envoyé seulement hors tour en cours (le lien « modifier » le dit sinon). Le `turn_id` est celui
  du `turn.started` du message (messages envoyés depuis ce panneau) ou de son `user.message` (rejeu, autre appareil).
- **Compléments** (révision 9) : `message.complement` pendant un tour seulement ; avant `message.complement.result`,
  le complément est suivi par son `request_id`, puis par `complement_id`. À `read`, la réponse reçue jusque-là reste
  au-dessus du complément ; le texte final de `assistant.message`, s'il commence par elle, n'est affiché qu'à partir
  de la suite. `mode: suite` : message « traité comme la demande suivante » (le serveur renvoie son `user.message`).
  Un complément refusé (`error` avec son `request_id`) revient dans la saisie.
- **Annulation** : un point d'annulation par tour, posé à la première modification. Si l'utilisateur modifie le
  document pendant le tour, un nouveau point est posé à la modification suivante de l'assistant.
- **Fermeture de VLCAD** : `turn.cancel` pour le tour en cours, puis fermeture 1000.

## Non pris en charge dans cette version

- **`run_command`** : la ligne de commande de VLCAD ouvre des dialogues et des fichiers par leur chemin. Les
  outils de construction ci-dessus la remplacent sans donner accès au disque.
- **`compute_quote`** (devis) et **`GET /devices`** (liste des appareils), facultatifs.
- Tours enregistrés par un serveur antérieur à la version 0.7.5 : sans `user.message`, leurs questions
  n'apparaissent pas au rejeu.
