# Plan de finition : du système corrigé au système fini (12 décembre 2026)

**Statut : proposition, rien n'est commencé.** Ce plan réunit, dans un seul ordre de marche, tout ce qui reste de l'audit de
l'interface du 12 décembre (`docs/testing/ui-audit-2026-12-12.md`, § 9.1 et § 10, pull request #68), les zones qu'aucun audit
n'a couvertes (§ 9.2), la capsule « En cours » (#78, ADR-0074) et les propositions de finition faites au propriétaire le même
jour. Il ne remplace ni le cahier des charges ni le design system : chaque ligne y renvoie, et une ligne qui demande une règle
nouvelle passe d'abord par une décision du propriétaire (§ 4) ou un ADR.

## 1. L'objectif et sa règle

L'objectif est le **niveau de finition** des meilleurs systèmes de bureau, pas leur apparence. Depuis le 1er décembre
(ADR-0068), la règle est : **familier dans les habitudes, distinct dans la forme**. On garde les habitudes (barre de menus
globale, Dock flottant centré en bas, contrôles en haut à gauche, Super comme touche de commande, recherche au clavier, Espace
pour Regard, fenêtres flottantes d'abord) ; chaque forme est celle de Grassfield.

Ce niveau ne vient pas d'une esthétique particulière. Il vient de quatre choses, que ce plan traite dans l'ordre :

1. **La précision** : chaque trait sur la grille de pixels, à 1, 1,25 et 2 ; aucune ombre fantôme ; aucun flash.
2. **La cohérence** : un seul composant par rôle, une seule valeur par décision, une seule source de lumière. Le système doit
   paraître dessiné par une seule main.
3. **La continuité** : un mouvement qui ne saute jamais, qui suit les doigts et qu'on peut interrompre.
4. **La signature** : des formes que l'on reconnaît comme Grassfield en cinq secondes (porte D1b) : la Brume des Highlands, la
   ligne d'horizon, Sprout, la capsule « En cours ».

Chaque ligne de ce plan passe le test de `CLAUDE.md` : *familière dans l'habitude, différente dans la forme ?* Aucune n'est
justifiée par un autre système. Celles qui ajoutent une forme disent pourquoi elle n'est pas une copie (colonne « Forme »).

## 2. Où on en est

| Pull request | Groupe | Contenu | État |
|---|---|---|---|
| #68 | V | réponses du propriétaire (Q-46 à Q-50), suivi § 9, plan § 10 | brouillon |
| #69 | P | une grille de pixels (ADR-0073, `PixelGrid`), `tst_pixelgrid` à 1, 1,25 et 2 | brouillon |
| #70 | S | ombres et jointures (O1, O3 à O7, O10) | brouillon |
| #71 | A | apps tierces (C4, A1 à A3) | brouillon |
| #72 | M | flou en fondu (C3, Q-47), mouvement (M1 à M10) | brouillon |
| #73 | T | symboles 16/20 (Q-49), Store à 13 (Q-50), graisses | brouillon |
| #74 | R12 | invites et verrouillage (revue de sécurité) | brouillon, base #72 |
| #75 | K | survol Q-46, cibles, plaques de Réglages | brouillon |
| #76 | D | provenance des jetons (D1a reformulé, deux opacités refondées) | brouillon |
| #77 | B | matrice de finition (`tests/visual/matrix.sh`) | brouillon |
| #78 | — | proposition de la capsule « En cours » (ADR-0074, Q-51) | brouillon |

Sur les 74 constats de l'audit (§ 9.1) : 43 corrigés (dont C2, encore à voir à l'écran), 7 partiels, 15 reportés, 8 non
vérifiés à l'écran et 1 préparé (D5, les captures). Aucune surface n'est
encore déclarée finie au § 16.3 du design system, faute de captures de référence.

## 3. Les jalons

Sept jalons, chacun avec une **sortie mesurable**. Un jalon ne commence que lorsque ceux dont il dépend sont sortis ; à
l'intérieur d'un jalon, les lignes sont indépendantes et peuvent avancer en parallèle (une pull request par ligne, `CLAUDE.md`
§ 5). Tailles comme au § 10 de l'audit : **S** (quelques fichiers), **M** (un composant ou une app), **L** (plusieurs apps ou le
plugin). Les fichiers et les tests des constats sont au § 10 de l'audit ; ce plan ne les recopie pas.

### J0. Fusionner et regarder (le propriétaire)

| # | Travail | Taille |
|---|---|---|
| J0.1 | Fusionner dans l'ordre : #69 (la grille sert à tout), #76, #71, #70, #73, #72, puis #74 après la revue de sécurité, #75, #77, #68. Les conflits attendus (`Dock.qml`, `ToolButton.qml`, `WindowControls.qml` entre #69, #72 et #75) sont décrits dans les pull requests. | M |
| J0.2 | Les vérifications du § 9.3 de l'audit, dans la session imbriquée, aux échelles 1, 1,25 et 2. Résultats écrits au § 8.1, constat par constat. | M |
| J0.3 | Les décisions du § 4 de ce plan (Q-51 à Q-57), dans le cahier des charges § 13. | S |

**Sortie** : #68 à #77 fusionnées ; § 8.1 rempli ; chaque « non vérifié » du § 9.1 devient « juste » ou « à corriger ».

### J1. Les fondations que l'écran débloque

Les constats qui attendent de voir l'écran avant de choisir leur correction. Chaque correction est décrite, selon le résultat,
au § 10.2 de l'audit.

| Constat | Ce qui se fait | Dépend de | Taille |
|---|---|---|---|
| C1 | Restreindre ou retirer la règle `gf-shell-blur` ; voile de capture et invites dans leur couche (invites : PR R12 à part). | J0.2 point 2 | M (+ R12) |
| O12 | `no_shadow` par classe d'app qui dessine son cadre, ou « juste » au § 16.3. | J0.2 point 3 | S |
| O8 | La feuille d'impression prend la forme de l'alerte de permission (#70). | J0.2 point 4 | S |
| O9, O11 | Régions du Dock et régions arrondies quantifiées sur le pixel de l'écran, ou limite de Wayland écrite. | J0.2 | S |
| M3 | Le bord poussé sans anti-rebond quand l'apparence change. | J0.2 | S |
| T9 | Titre du plugin à `window.titleSize`, converti selon l'unité de `renderText`. | lecture des en-têtes de Hyprland | S |
| T10 | Icônes d'état tierces teintées au ton de la barre. | J0.2 | S |
| K16 | Choix de fichier de Réglages par le portail. | test sans plugin de thème Qt | S |
| O5 (reste) | Menus et listes des apps en fenêtres, ou marge qui couvre l'ombre. | J0.2 | M |

**Sortie** : plus aucun « non vérifié » au § 9.1 ; aucune ombre double ni flou hors forme sur les captures de J0.2 refaites.

### J2. Une seule main : un composant par rôle

C'est le gain le plus visible : un bouton, un champ, un popover, une alerte, une sélection, partout pareils. Chaque migration
finit par un **contrôle statique** qui empêche la forme faite main de revenir.

| Constat | Ce qui se fait | Contrôle qui verrouille | Taille |
|---|---|---|---|
| K1 | `SidebarRow` (ou une propriété de `SidebarPanel`) : une règle de sélection (`accent` fenêtre active, `inactiveSelection` sinon) pour Fichiers, le Store, l'Aperçu, Activité. | `tst_pixelgrid` + test du composant | M |
| K3 | 39 fichiers sur `Button`/`ToolButton` ; `StoreButton` devient une variante. Une app par PR. | `tests/ci/buttons.py` (nouveau) : `Accessible.Button` hors des composants partagés refusé, exceptions motivées | L |
| K5 | Neuf champs sur `TextField`/`FieldFrame`/`SearchField`. | même contrôle pour `Accessible.EditableText` | M |
| K6 | Sept popovers sur `Popover`. | contrôle : un `Shape` en forme de queue hors de `Popover` refusé | M |
| K7 | `shell/overlay/Dialog.qml` sur `AlertFrame` et `AlertButtons` ; `Ui/Sheet` écrit comme la forme des feuilles. | `tst_glassclasses` | M |
| K8 | `StateMessage` pour les douze états faits main. | `tst_statemessage` étendu | M |
| K11, K12 | Grilles sur `SelectionRing` ; pastilles sur `SwatchRow`. | `tst_selectionroles` | S |
| K14 | Deux tailles de bouton-icône (28 avec symbole 20, 24 avec symbole 16). | `tst_tokens` | M |
| K2 (reste) | Opacités de survol hors norme sur `material.hoverOpacity`. | `tst_hoverrule` | S |
| Délais | **Un seul délai d'infobulle.** Aujourd'hui deux valeurs : `dock.tooltipDelay` 250 et `control.tooltipDelay` 500. Une décision (Q-56) ; les autres délais de survol (menu de la capsule, ressort de dépôt `drop.springDelay` 500) renvoient au même jeu de jetons. | `tst_tokens` | S |

**Sortie** : les trois contrôles statiques passent sans exception non motivée ; `just check-quick` les exécute.

### J3. Typographie et symboles

| Constat ou proposition | Ce qui se fait | État vérifié aujourd'hui | Taille |
|---|---|---|---|
| T2, T3, T6, T7, T11, T12 | Comme au § 10.4 de l'audit (un chevron, symboles Grassfield dans Fichiers, échelle complète, hauteurs de ligne, élision, couleurs calculées en jetons). | — | S à L |
| Symboles et Taille du texte | Les symboles suivent Taille du texte avec le texte qu'ils accompagnent (16/20/24 × `textScale`, arrondi sur la grille). | `Icon.qml` ne lit pas `textScale` aujourd'hui. | M |
| Graisse des symboles | La graisse du trait suit celle du texte voisin : régulier près du corps, plus appuyé dans la barre de menus. Deux jeux dessinés sur la même grille (le jumeau gras du chevron de #73 en est le premier). | Un seul jumeau gras existe. | M |
| Fraunces tenu | Un contrôle statique : Fraunces seulement dans les rôles d'affichage (horloge, titres de page, premier lancement) ; jamais dans un menu, un contrôle ou la barre. | La règle est dans `CLAUDE.md` § 3 ; aucun contrôle dans `tests/ci/`. | S |
| Interlettrage | Un contrôle : aucun `font.family` posé à la main qui contourne `Appearance.fontFamilyFor` et `tracking`. | `fontFamilyFor` (Inter Display dès 20 px) et `tracking` existent dans `Appearance.qml`. | S |

**Sortie** : la ligne « Typographie » du § 16.1 tenue sur toutes les surfaces ; captures en français à 1366 × 768 et Taille du
texte 1,3.

### J4. Lumière, matière, profondeur

| Constat ou proposition | Ce qui se fait | Forme (pourquoi ce n'est pas une copie) | Taille |
|---|---|---|---|
| O2 | Le plugin dessine l'ombre réduite des fenêtres inactives. **ADR d'abord** (le plugin prend une part du rendu de Hyprland), `just check` complet, P3 mesuré. | L'ombre est celle du § 7 du design system, valeurs Grassfield. | L |
| P9, P11 (reste) | Surfaces restantes sur `PixelGrid`, une scène `tst_pixelgrid` par surface partagée ; Popover d'une seule forme. | — | L |
| Une source de lumière | Revue de la direction de la lumière : liseré de rosée de la Brume (en haut), ombres (vers le bas), tuiles d'icônes, curseurs. Toute exception devient un jeton corrigé. | La rosée est propre à la Brume (`Material.qml`). | M |
| Grain partout | Le grain de la Brume dans la barre de titre du plugin et les menus des apps tierces, fixé à l'écran comme dans le shell. | Le grain est l'empreinte de la Brume. Aucun grain dans `compositor/src/` aujourd'hui. | M |
| Brume selon le moment du jour | La teinte de la Brume et la couleur des ombres se réchauffent très légèrement au fil des phases du fond d'écran, dans les limites de D1a et A2 sur les trois niveaux. Suspendu par Contraste accru et Réduire la transparence. **Décision Q-52, puis ADR** (traverse le shell, les apps et le plugin). **Fait le 12 déc.** (ADR-0075) : jetons des trois phases (D1a et A2 vérifiés sur les trois niveaux), `MistPhase.js`, `Appearance.mistTintOn` et `shadowOn`, passage avec le fond ; les apps gardent la teinte du jour (leur Brume est opaque) ; restent l'aperçu de pavage du plugin (décision 7 de l'ADR) et le verrouillage et la connexion (suite R12). | Une Brume qui suit la lumière des Highlands : propre au système, liée à ses fonds. | M |

**Sortie** : `edge_measure.py` et les captures montrent un état actif/inactif lisible par l'ombre seule (et pas seulement par la
couleur) ; P3 inchangé avec l'ombre du plugin.

### J5. Mouvement et micro-interactions

| Constat ou proposition | Ce qui se fait | État vérifié aujourd'hui | Taille |
|---|---|---|---|
| M6, M8, M11 | Comme au § 10.5 de l'audit (hauteurs animées, icônes préchargées sous P5, verrouillage tranché par la revue de sécurité, R12). | — | S à M |
| Interruptible partout | Chaque ouverture/fermeture reprend depuis sa position et sa vitesse (ADR-0059) ; un contrôle repère une animation d'entrée qui repart de zéro. | ADR-0059 existe ; son application n'est pas vérifiée surface par surface. | M |
| Gestes qui suivent les doigts | Changement de bureau, repli et restauration des fenêtres suivent le pavé du début à la fin, avec relâche selon la vitesse. | La Vue d'ensemble suit déjà le geste. | L |
| P3 sur les gestes signature | Seuil proposé : 99 % d'images à l'heure sur la Vue d'ensemble, le changement de bureau, Sprout et le redimensionnement (la porte P3 générale reste à 95 %). **Décision Q-57.** | P3 à 95 % (`docs/testing/gates.md`). | M |
| Sous-menus tolérants | Un sous-menu ne se ferme pas quand le pointeur traverse en diagonale vers lui (zone de visée calculée dans `MenuNav.js`). | Absent de `PopupMenu`, `MenuNav.js`, `MenuPlace.js`. | S |
| Saisie pour sauter | Taper les premières lettres sélectionne la ligne dans les menus, les listes et Fichiers. | Absent des menus et de `FileList.qml`. | M |
| Dépôt à ressort | Un dossier survolé par un glisser s'ouvre après `drop.springDelay` ; l'attente est montrée par la ligne d'horizon qui se remplit sous la cible. Étendu au bureau et aux dossiers du Dock. | Le ressort existe dans Fichiers et `TilingPopover` ; pas l'indice. | M |
| Anneau de dépôt partout | Toute cible de dépôt montre `DropRing`. | `DropRing` dans 10 fichiers. | S |

**Sortie** : la ligne « Mouvement » du § 16.1 tenue ; chaque mouvement a sa forme Réduire les animations (fondu ≤ 100 ms) dans
la même pull request ; P3 (et Q-57 si accepté) passe en session réelle.

### J6. La signature Grassfield

Ces lignes ajoutent des formes. Chacune attend sa décision (§ 4), puis une maquette dans la toile « Grassfield — interfaces
complètes », puis un ADR si elle traverse les modules.

Maquettes des propositions (Q-52 à Q-55 et la continuité de session), illustrations à valider : toile « Grassfield —
propositions de signature », https://claude.ai/artifact/QtafbzkSABRzXpUdrSKzYb (privée au propriétaire jusqu'à ce qu'il la
partage). Les teintes nouvelles qu'elle montre sont indicatives : chacune doit encore passer D1a et A2.

| Proposition | Ce qui se fait | Forme | Taille |
|---|---|---|---|
| Capsule « En cours » | Selon ADR-0074 (#78) et Q-51 : `OngoingCapsule.qml`, `Ongoing.js`, jetons, spec, scénario visuel, une capture pour D1b. Coin des menus (`radius.menu` 12), jamais une pilule. | Une capsule de Brume qui pousse depuis la barre (Sprout), avec la ligne d'horizon. | M |
| Ligne d'horizon, fil conducteur | La ligne d'horizon devient la forme commune du progrès : chargement, téléchargement, piste des curseurs, indicateur de défilement, attente d'un dépôt. Jamais le long du haut d'une fenêtre (Q-44). **Décision Q-53.** | Elle vient des indicateurs du Dock : une seule ligne, du Dock aux apps. | M |
| Sprout généralisé | Tout ce qui naît d'un endroit pousse de cet endroit : une fenêtre depuis son icône du Dock, la capsule depuis la barre, un dossier depuis son icône, un menu depuis son titre. Jetons `motion.sprout*` existants. **Décision Q-54.** | Sprout est le mouvement Grassfield (R-7.2) ; ni rebond, ni génie. | M |
| Continuité de session | Démarrage, connexion (greetd, ADR-0071), verrouillage et bureau partagent l'illustration et la Brume, sans flash ni noir entre les étapes. **Audit du 12 déc.** : un seul sol (`session.ground`) de Plymouth au bureau, tenu par `tst_sessionexit` ; restent, en R12, la surface du verrouillage noire tant que son écran n'est pas connu, l'illustration du soir toujours montrée par la connexion et sa sortie sans sol transmis, la Brume du jour au verrouillage et à la connexion. | Une seule scène des Highlands du démarrage au bureau. | M |
| Illustrations des états vides | Les états vides et le premier lancement prennent une illustration Grassfield (famille `GrassfieldArtwork`) au lieu d'une page vide, via `StateMessage` (K8). Revue juridique D1c pour chaque dessin. **Décision Q-55.** | Le dessin des fonds d'écran, pas un pictogramme générique. | M |

**Sortie** : D1b passé avec les captures du bureau, de la capsule et d'un état vide : 7 personnes sur 8 disent « pas un Mac » en
3 s, 6 sur 8 reconnaissent Grassfield en 5 s.

### J7. Couverture et preuve

| Travail | Ce qui se fait | Taille |
|---|---|---|
| Références | `tests/visual/matrix.sh` (#77) sur la machine de référence ; le propriétaire approuve les candidates ; `just visual` devient bloquant. | M |
| Scénarios manquants | Un scénario par surface sans capture (§ 10.7 de l'audit), une PR chacun. | L |
| Échelles et écrans | 1,5 et 1,75 ; une fenêtre déplacée d'un écran à 1 vers un écran à 1,25 (le rapport change en cours de vie). | M |
| XWayland | Electron ancien, Java, Wine à une échelle fractionnaire ; choix du réglage XWayland de Hyprland (décision du propriétaire). | M |
| Accessibilité réelle | Passage Orca de bout en bout (R-8.2), clavier seul, simulation de daltonisme sur les captures, la loupe. | M |
| Combinaisons | Contraste accru + sombre + Brume légère + Taille du texte 1,3 + densité Dense, ensemble. | S |
| Contenus extrêmes | Des centaines de notifications, un Dock plein à 1366 × 768, un dossier de 10 000 fichiers, des noms très longs. | M |
| Couleur | Lumière de nuit, HDR et gamut large, profils ICC. | M |
| Tactile et tablette | Cibles, gestes et Regard au doigt. | M |
| Portes | P1, P2, P3, P5 en session réelle ; C1 (endurance), Q1 (zéro avertissement), Q3 (couverture ≥ 70 %). | M |
| Déclarations | Chaque surface dont les captures existent et dont le § 16.1 est rempli est déclarée finie au § 16.3 ; une lacune restante y est écrite avec la décision qui l'accepte. | S par surface |
| D1c | Revue juridique de la nouvelle direction, illustrations et icônes tierces comprises, avant toute sortie publique. | — |

**Sortie** : toutes les surfaces déclarées finies au § 16.3 ; toutes les portes de `CLAUDE.md` § 6 passées.

## 4. Les décisions du propriétaire

**Tranchées le 12 décembre** : Q-51 à Q-57, chacune avec la recommandation ci-dessous (cahier des charges § 13). Restent le réglage XWayland (après le test de J7) et M11 (revue de sécurité).

À écrire au cahier des charges § 13 (en français) avant le jalon qui en dépend. Une recommandation accompagne chaque question.

| Question | Objet | Recommandation | Jalon |
|---|---|---|---|
| Q-51 | Les cinq questions de la capsule « En cours » (ADR-0074). | Celles de l'ADR, coin `radius.menu`. | J6 |
| Q-52 | La Brume suit-elle le moment du jour ? Dans quelles limites ? | Oui, écart borné par D1a et A2, coupé par Contraste accru et Réduire la transparence. | J4 |
| Q-53 | La ligne d'horizon devient-elle la forme de tout progrès ? | Oui, jamais en haut d'une fenêtre. | J6 |
| Q-54 | Sprout pour tout ce qui naît d'un endroit ? | Oui, fondu seul sous Réduire les animations. | J6 |
| Q-55 | Des illustrations pour les états vides et le premier lancement ? | Oui, sous revue D1c. | J6 |
| Q-56 | Un seul délai d'infobulle (250 ou 500 ms) ? | Un jeton unique, valeur choisie à l'essai en session. | J2 |
| Q-57 | Un seuil P3 de 99 % pour les gestes signature ? | Oui, la porte générale reste à 95 %. | J5 |
| — | Le réglage XWayland de Hyprland. | À décider après le test de J7. | J7 |
| — | M11 : le verrouillage à 200 ms (ADR-0040) ou `motion.normal`. | À la revue de sécurité. | J5 |

## 5. Ce que ce plan ne fera pas

- Reprendre une forme d'un autre système : trois points colorés, pilule noire, grossissement du Dock, rebond au lancement,
  minimisation en génie, piles en éventail, point sous les apps ouvertes.
- Justifier une valeur par « comme macOS », dans le code, une source de jeton ou une pull request.
- Ajouter une transparence autre que la Brume, une réfraction ou un reflet spéculaire.
- Ajouter une dépendance, un service ou un langage sans le besoin et l'ADR qui le justifient.
- Désactiver un test pour passer au vert, ou toucher aux chemins R12 sans la revue de sécurité.

## 6. Quand dira-t-on « fini »

1. Le § 9.1 de l'audit ne contient plus ni « reporté » ni « non vérifié » sans décision qui l'accepte.
2. Chaque surface est déclarée finie au § 16.3, captures à 1, 1,25 et 2, clair et sombre, Contraste accru, Réduire la
   transparence, Réduire les animations, en français et à 1366 × 768.
3. Les contrôles statiques de J2 et J3 empêchent les formes faites main de revenir.
4. D1a, D1b, D1c, A2 et les portes P, C et Q passent.
5. Personne, devant le système, ne dit « c'est un Mac » ; tout le monde reconnaît Grassfield.
