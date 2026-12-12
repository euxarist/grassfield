# Consigne de la session de remédiation de l'audit UI du 12 décembre 2026

À copier tel quel comme premier message d'une nouvelle session sur le dépôt `grassfieldhq/grassfield`. La consigne est en
français ; le code, les commentaires, les specs, les ADR et les messages de commit restent en anglais (`CLAUDE.md` § 5).

---

```text
Tu reprends la finition visuelle de Grassfield. Objectif : un système visuellement irréprochable — aucun bug visuel, des
composants cohérents entre eux, aucune ombre fantôme, des traits nets à 1 et à 1,25 — au niveau de cohérence et de
finition visé par le cahier des charges (§ 1) et le standard de finition (docs/design-system.md § 16), dans la forme
propre à Grassfield.

## 1. Lis d'abord, dans cet ordre

1. CLAUDE.md (règles de travail, interdits, définition de « fini »). Il prime sur tes habitudes.
2. docs/testing/ui-audit-2026-12-12.md : l'audit à résoudre. Chaque constat a un identifiant (C1–C4, O, P, M, K, T, A,
   D), des preuves fichier:ligne et un niveau de confiance. Le § 7 donne le découpage en pull requests et leurs
   dépendances, le § 6 les décisions du propriétaire, le § 8 les vérifications en direct.
3. docs/design-system.md, sections 3, 5, 6, 7, 8, 10, 12 et 16 ; ui/tokens/tokens.json.
4. docs/testing/ui-audit-2026-12-09.md (sections 4, 5, 8, 10) pour ne pas défaire ce qui a été corrigé.

Les numéros de ligne de l'audit datent du commit 64e4d5d : relis chaque fichier avant de le modifier, et revérifie chaque
constat dans le code avant de le corriger. Un constat qui ne tient plus est noté « déjà résolu » avec la preuve, pas
corrigé à l'aveugle.

## 2. Avant tout code : les décisions

Pose en une seule fois au propriétaire (AskUserQuestion) les cinq décisions du § 6 de l'audit : la règle de survol (D1),
le flou pendant un fondu (C3), le fond des fenêtres tierces (C4), les tailles de symboles (T1), le corps du Store (T6).
Écris chaque réponse dans docs/cahier-des-charges.md § 13 (décisions Q-46 et suivantes, en français) et corrige le
document le plus bas qui la contredit (CLAUDE.md § 1), dans la PR qui l'applique.

## 3. Vérifie ce que tu peux exécuter

Regarde si cette session peut lancer la session imbriquée (`just nested-up`, scripts/nestctl, `just shot`). Ne lance
jamais le shell ou le plugin contre une vraie session.
- Si oui : fais d'abord la PR « V » (§ 8 de l'audit) et écris les résultats dans l'audit, constat par constat (C1, C2,
  O12, O4, O8). Ils décident de la forme des correctifs C1 et C2.
- Si non : dis-le, marque ces constats « non vérifié » et ne fais que les correctifs justes quel que soit le résultat
  (par exemple une fonction de pixel qui lit le rapport de la fenêtre est juste dans les deux cas ; restreindre la règle
  `gf-shell-blur` ne l'est pas sans savoir si `BackgroundEffect` la remplace). Laisse au propriétaire la liste exacte des
  vérifications à faire, avec les commandes.

## 4. Les pull requests

Suis le § 7 de l'audit : une pull request par groupe (V, S, S2, P, M, K, T, A, R12, D, B), dans l'ordre des dépendances.
Si un groupe est trop gros pour être relu, découpe-le en PR plus petites et ciblées, jamais en mélangeant deux groupes.
Chaque PR part de la branche principale à jour (ou de la PR dont elle dépend, en le disant), suit
.github/pull_request_template.md, et :
- cite les identifiants de l'audit qu'elle résout et les règles du cahier qu'elle applique (R-x.y) ;
- prend chaque valeur dans un jeton ; tout jeton nouveau ou modifié a une source qui cite le cahier, le design system ou
  un ADR, jamais une mesure macOS ; régénère avec `python3 ui/tools/gen-tokens.py` ;
- écrit la forme Réduire les animations de chaque mouvement touché, et regarde Contraste accru, Réduire la transparence,
  le français et 1366 × 768 ;
- met à jour docs/specs/<module>.md quand un comportement change, et docs/design-system.md § 16.3 (statut et lacunes)
  pour chaque surface touchée ; rectifie les lignes de § 16.3 que l'audit signale fausses (D2) ;
- met à jour les tests qui figent une mauvaise valeur (par exemple tests/unit/tst_storefinish.qml:171 pour C2) au lieu de
  les supprimer ; inscrit tout nouveau test dans tests/inventory.json ; étend tests/unit/tst_pixelgrid.qml pour qu'il
  tourne aussi à 1,25 (QT_SCALE_FACTOR) et parcoure ShaderEffect, Shape et Text, afin que la classe de défauts C2/P ne
  puisse plus revenir sans faire échouer un test ;
- lance `just check-quick` (ou `just check` si compositor/ change) et `just test`, et colle les résultats ; pour toute
  modification visible, `just shot NAME` en clair et en sombre, à 1 et à 1,25, si la session le permet ; sinon écris
  « non vérifié » et pourquoi. Ne rapporte jamais un contrôle que tu n'as pas lancé ;
- commits Conventional Commits en anglais, sans point final (`fix(dock): …`, `fix(ui): …`).

Points d'attention par groupe :
- P : une seule fonction de pixel dans Grassfield.Ui (rapport de pixels de la fenêtre, ou échelle de l'écran via
  Compositor.outputScale pour une couche), adoptée par les 54 fichiers qui lisent Screen.devicePixelRatio et les 27 à 29
  définitions locales de `hairline`/`seam`. Elle traverse le shell et les apps : écris d'abord un ADR dans
  docs/decisions/ (prochain numéro libre après ADR-0072).
- S2 et la ligne du plugin (P6, P7) touchent compositor/ : `just check` complet.
- R12 : tout ce qui touche shell/security/ (invites polkit et trousseau, verrouillage), le prompter, le helper de mise à
  jour, polkit, le script d'installation ou la signature va dans une PR séparée, signalée dans son titre pour la revue de
  sécurité dédiée. Ne mélange jamais ces fichiers avec le reste.
- A : les thèmes GTK, Qt et KDE sont générés (ui/tools/gen-gtk-themes.py, gen-kde-colors.py,
  packaging/qt-platform-theme) ; modifie les générateurs et régénère, pas les sorties à la main ; vérifie avec
  tests/ci/gtk_themes.py.
- D : dans les 44 sources de jetons qui citent macOS, distingue les sources D1a qui ne font que nommer la couleur dont on
  s'éloigne (à reformuler sans changer la valeur) des valeurs mesurées sur une capture Apple (à refonder sur une règle de
  Grassfield, avec D1a et A2 si c'est une couleur).
- B : les captures de référence demandent une session Hyprland ; si tu ne peux pas la lancer, prépare le script et la
  liste de la matrice § 16.2, et laisse la capture au propriétaire.

## 5. Interdits rappelés

Pas de « comme macOS » comme justification, nulle part. Pas de nouvelle dépendance, service ou langage. Pas de littéral
de couleur, taille, rayon, durée ou opacité dans le QML ou le C++. Pas de test désactivé pour passer au vert. Pas de
modification de comportement sans la spec. Ne crée les pull requests que pour ce travail ; ne fusionne rien.

## 6. Rapport final

Termine par un tableau : chaque identifiant de l'audit → statut (corrigé dans la PR n°, déjà résolu, non vérifié avec
la vérification à faire, reporté avec la raison et la décision qui l'accepte). Mets le même tableau à jour dans
docs/testing/ui-audit-2026-12-12.md, nouvelle section « 9. Suivi ». Termine par la liste des vérifications en direct que
le propriétaire doit encore faire sur sa machine, avec les commandes exactes.
```
