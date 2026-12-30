# Audit : la fluidité de l'IA dans le système

| | |
|---|---|
| **Date** | 30 décembre 2026 |
| **Version auditée** | `1.0.0-rc21` (`155883c4`) |
| **Demande** | Auditer toute l'intégration de l'IA, sa fluidité surtout, pour qu'elle soit presque en avance sur son temps. |
| **Périmètre** | Demander, Dire, Agir, Pourquoi, les commandes de texte, l'écran, les fichiers, Garder, la dictée, Agent Usage, les réglages |
| **Référentiel** | Cahier § 6.15, ADR-0094, `docs/specs/command-palette.md` § 3.8, `say.md`, `ask-services.md`, `act.md`, `text-commands.md` ; Omarchy 4.6.3 |
| **Statut** | Constat et recommandation. Aucun code n'est modifié. |
| **Suites** | IA-02 corrigé ensuite, pour la touche, Réglages et le collage de Hex ; restent l'essai avec un micro et la garde de Retour pour Superwhisper. Corrigés le même jour, après l'audit : IA-01, IA-03 et IA-04 (`tests/shell/search_ask.sh`, `search_explain.sh`, `search_say.sh`). IA-05, IA-07 (Q-181), IA-08, IA-09 et la phrase d'IA-10 aussi (`ask_agent.sh`, `tst_searchlocalmodel`) ; IA-05 n'est pas essayé avec un vrai compte. IA-06 corrigé autrement : la consigne n'a pas changé, `num_batch: 128` fait reprendre Ollama plus loin dans la consigne ; une phrase passe de 11 à 32 s à environ 6 s sur ce banc, et les 100 phrases donnent toujours 96 (`docs/specs/say.md` § 3). La suite est le lot 14 (Q-176, `docs/release/jose-plan.md`). |

## 1. Verdict

**En avance sur la confiance, en retard sur la vitesse et sur la voix.**

- **En avance** : la destination est écrite avant l'envoi, rien ne part sans un choix, Dire montre ses actions avant de les faire et sait tout
  annuler, un agent demande l'accord à Grassfield lui-même. Un seul point à y reprendre : le compte Codex (IA-05).
- **En retard** : avec le modèle que Réglages conseille, Demander reste **3 min 37 s sans un mot** sur ce banc. Le même modèle répond en 3 s si on
  lui dit de ne pas raisonner d'abord, ce que toutes les autres fonctions font déjà.
- **Coupée** : sur une installation neuve d'Omarchy 4.6.3, Grassfield ne donne **aucune touche** à la dictée livrée, et propose d'en installer une autre.

Quatre corrections (IA-01 à IA-04) et une décision (IA-07) changent l'essentiel. Aucune n'est une fonctionnalité nouvelle (Q-163).

## 2. Les mesures

Conteneur à 4 cœurs, sans carte graphique ; Ollama 0.40.26 ; `qwen3.5:4b` en Q4_K_M, le modèle que Réglages conseille. Les demandes sont celles que
fabriquent `LocalModel.js` et `Say.js`. **Une seule exécution par ligne** : l'ordre de grandeur est sûr, pas la décimale.

| Demande | Premier mot | Fin |
|---|---|---|
| Demander, **tel qu'envoyé aujourd'hui**, modèle à charger | **216,9 s** | 321,0 s |
| Demander, sans raisonnement, modèle à charger | 3,1 s | 59,3 s |
| Demander, sans raisonnement, modèle chargé | 0,5 s | 61,7 s |
| Le même, avec une consigne de brièveté | 1,0 à 1,1 s | **8,3 et 12,1 s** |
| Dire, première phrase | — | 19,1 s |
| Dire, phrases suivantes | — | 10,2 à 13,9 s |
| Un texte qui demande plus de place, puis retour à Demander | + 2,9 s à chaque sens | |

Le raisonnement a pris environ 1 200 jetons. Une carte graphique raccourcit l'attente sans la supprimer : à 40 jetons par seconde, ce serait encore
30 s de silence (calcul, pas mesure).

## 3. Les constats

P1 : à corriger avant la 1.0. P2 : gêne réelle. P3 : finition.

| # | Niveau | Constat | Où | Correction proposée | Preuve |
|---|---|---|---|---|---|
| IA-01 | **P1** | **Demander laisse le modèle raisonner en silence.** `askModel` n'envoie pas `think: false`, alors que Dire, Pourquoi, les textes, l'écran et les fichiers le font. L'écran dit « En attente d'une réponse… » tout du long. La limite de 3 min de silence ne joue pas : chaque ligne de raisonnement, invisible, la remet à zéro. | `Search.qml` `askModel` ; `LocalModel.js` `askBody`, `beat` | `quick: true` dans `askModel`. La spec 3.8 (« What is sent ») et le test 2 de `search_ask.sh`, qui compare les demandes entières, changent avec. | Mesuré ; écran lu sur la vraie Recherche |
| IA-02 | **P1** | **La dictée d'Omarchy 4.6 est inconnue de Grassfield.** Omarchy 4.6.3 installe Superwhisper et le choisit d'origine ; Hex est l'autre choix. Grassfield ne lie sa touche que si `voxtype` est là : avec Superwhisper ou Hex seul, 0 touche de dictée, et l'interrupteur est grisé. Réglages dit alors « La dictée a besoin de Voxtype » à quelqu'un dont la dictée marche. Avec Hex, Omarchy colle par `o.universal_paste`, que la session Grassfield ne définit pas : les mots resteraient dans le presse-papiers. Omarchy donne aussi à Superwhisper son propre raccourci, Ctrl+Alt+Espace, que Grassfield prend pour changer de clavier quand il y en a deux. Et la garde qui empêche la dictée d'appuyer sur Retour ne lit que l'état de Voxtype. | `bindings.lua` (« Dictation ») ; `KeyboardPage.qml` ; `Dictation.qml` | Lier la touche quand le programme choisi par `omarchy-default-dictation` est installé (la règle d'Omarchy) ; définir le collage qu'Omarchy appelle ; nommer l'outil présent dans Réglages. Ne pas y écrire « reconnue sur cet ordinateur » pour Superwhisper, dont le paquet se dit « local and cloud ». La garde de Retour pour ces deux outils reste à étudier. | Touches : vraie configuration Lua, `hl` simulé. Reste : lu dans les paquets d'Omarchy 4.6.3 |
| IA-03 | P2 | **« La réponse est trop longue : en voici le début », au-dessus de rien.** C'est ce qui s'affiche, comme une réponse terminée, quand le raisonnement remplit toute la place du modèle. | `Search.qml` `endText`, `answerEnded` | Sans texte, dire que le modèle n'a pas donné de réponse, dans l'état « échec ». | Vu sur la vraie Recherche, avec un faux Ollama |
| IA-04 | P2 | **Le modèle choisi d'origine est le premier par ordre alphabétique.** Avec `gemma4:e2b` et `qwen3.5:4b`, Grassfield prend Gemma, et Dire disparaît sans un mot dans la Recherche, même si la personne vient d'installer le modèle conseillé. | `LocalModel.js` `chooseModel` | Sans choix de la personne, préférer un modèle qui a réussi la mesure de Dire, puis le premier par nom. | Vu sur la vraie Recherche |
| IA-05 | P2 | **Demander à Codex ignore le compte choisi.** Quand Omarchy a plusieurs comptes Codex, son panneau, et Agent Usage de Grassfield, changent le compte actif. `grassfield-ask` prend toujours `~/.codex`, et Codex ne dit que « ChatGPT » : rien ne montre que c'est l'autre compte. Pour Claude, Omarchy déplace la connexion dans `~/.claude`, donc la question suit, sauf pendant qu'une session ouverte retient l'ancien compte. | `packaging/bin/grassfield-ask` `chosen_folder` | Demander le dossier à `omarchy-agent-account-home` quand la commande existe. **Relecture R12** : le dossier entre dans la boîte. | Les deux réponses comparées, registre fabriqué |
| IA-06 | P2 | **Dire relit la moitié de sa consigne à chaque phrase.** 936 jetons sont communs d'une phrase à l'autre, mais Ollama reprend au 440ᵉ : environ 7 s perdues à chaque fois sur ce banc. Préparer le modèle à l'ouverture de la Recherche ne gagne que sur la première phrase, et coûte de la batterie : je ne le conseille pas. | `Say.js` `INSTRUCTIONS` | Raccourcir la consigne. Cela demande de refaire la mesure des 100 phrases (seuil : 95). | Journal d'Ollama |
| IA-07 | P2 | **Une réponse de Demander est longue pour un champ de recherche.** « C'est quoi un lac ? » donne 332 jetons en une minute ; avec une consigne de brièveté, 42 jetons en 8 s. Claude et Codex reçoivent déjà « réponds directement et brièvement » ; le modèle de l'ordinateur, non. | `LocalModel.js` `askBody` ; ADR-0067 D-4 | Envoyer la même consigne. **Décision du propriétaire** : la promesse « seul le texte tapé est envoyé » devient « le texte tapé et une consigne fixe ». Rien ne quitte l'ordinateur pour autant. | Mesuré |
| IA-08 | P3 | **Un texte long recharge le modèle, et la question suivante aussi.** Passer de 4 096 à 8 192 jetons de place coûte 2,9 s, et autant au retour. | `TextCommands.js` `room` | Garder pour la question suivante la place déjà chargée. | Mesuré |
| IA-09 | P3 | **Le chemin court existe, mais rien ne le dit.** ↑ puis Retour mène droit à Demander, qui est toujours la dernière ligne (celle du dernier service, si Claude ou Codex est activé). La spec dit « ↓ puis Retour », ce qui n'est vrai que si aucune autre ligne n'est là. | `command-palette.md` § 3.8 | Corriger la spec, et dire la touche dans l'aide. | Compté sur la vraie Recherche |
| IA-10 | P3 | **Les modèles locaux d'Omarchy ne sont pas vus.** `omarchy models use best text` sert un modèle à partir du port 11435, avec une clé. Qui l'a fait lit pourtant dans Réglages qu'aucun modèle n'est trouvé. | ADR-0094 D-9 | Avant la 1.0, une phrase dans Réglages. Les utiliser vraiment est pour J3 : lire la clé d'un autre outil demande R12, et Dire demande une mesure par modèle. | Lu dans `omarchy-local-ai` 0.22.0 |

**Le trou commun** : les 14 scripts de test de l'IA lancés ici passent tous. Aucun ne joue un modèle qui raisonne (seul un test unitaire
en lit une ligne), ni une dictée autre que Voxtype.

## 4. Les gestes, de Super+Espace à la réponse

| Ce qu'on veut | Après avoir tapé la phrase | Avis |
|---|---|---|
| Demander | ↑, Retour | Court |
| Dire | Page suivante, Retour, lire la liste, Retour | Court pour ce qu'il engage |
| Résumer ou traduire un texte | Le copier d'abord ; puis la commande, la relecture, l'envoi | Un geste de trop : le texte sélectionné n'est pas proposé |
| Poser une question de suite | Tout retaper, avec le contexte | Impossible aujourd'hui (A4, hors 1.0) |
| Faire autre chose pendant la réponse | Fermer la Recherche arrête la question | Gênant à 60 s, acceptable à 10 s : IA-07 le règle en grande partie |

Page suivante mène à Dire quand rien d'autre n'est trouvé ; sinon il faut un appui par groupe de résultats.

## 5. Face à la fin de 2026

Pour situer Grassfield, jamais pour justifier une forme. **Ces lignes viennent d'extraits de recherche : les pages n'ont pas pu être ouvertes d'ici.**

| Ce que d'autres font | Grassfield |
|---|---|
| Raycast : modèles locaux par Ollama, texte sélectionné comme contexte, questions de suite ([Quick AI](https://manual.raycast.com/ai/quick-ai), [modèles locaux](https://manual.raycast.com/ai/local-models)) | Modèles locaux : oui. Sélection et suite : non |
| macOS 27 : conversations depuis la recherche, contexte de l'écran, actions dans les apps, avec un résultat inégal selon les apps ([MacStories](https://www.macstories.net/stories/macos-27-the-macstories-review/6/), [MacRumors](https://macrumors.com/2026/06/08/siri-conversations-macos-27-spotlight)) | L'écran : oui, sur une zone que la personne dessine. Les menus des apps : construits, fermés (67 sur 100) |
| Newelle, sous GNOME : un assistant qui se branche à des serveurs MCP ([Phoronix](https://phoronix.com/news/gnome-ai-newelle-mcp-server)) | L'inverse, et plus rare : le bureau est lui-même le serveur, et demande l'accord |
| Ubuntu : une IA facultative, locale d'abord ([TechPowerUp](https://www.techpowerup.com/355220/ubuntu-details-ai-desktop-integration-optional-local-first-privacy-and-security-by-design)) | Déjà la règle ici |

**Ce que je n'ai vu dans aucun de ces extraits** : une liste d'actions montrée avant d'agir puis annulée d'un geste, un diagnostic mesuré sans modèle, et une
phrase gardée comme commande qui marche ensuite sans modèle. C'est l'avance de Grassfield : elle mérite d'être rapide.

## 6. L'ordre que je propose

1. **Tout de suite, une pull request** : IA-01, IA-03, IA-04, avec un faux modèle qui raisonne dans `search_ask.sh`. Petit, et c'est le plus grand gain. La demande
   envoyée change, donc relecture R12, comme pour la tranche 1.2 de l'ADR-0094.
2. **Une autre** : IA-02, à essayer sur un vrai Omarchy 4.6.3 avec un micro.
3. **Ta décision** : IA-07. Je conseille oui.
4. **Avec relecture R12** : IA-05.
5. **Si le temps le permet avant la 1.0** : IA-06, IA-08, IA-09, et la phrase d'IA-10.
6. **Après la 1.0 (J3)**, dans cet ordre : le texte sélectionné, la question de suite, les modèles locaux d'Omarchy. Les deux premières sont ce qui manque
   le plus face à la fin de 2026.

## 7. Ce qui n'est pas vérifié

- Les temps sur un vrai ordinateur, avec ou sans carte graphique.
- La qualité des réponses sans raisonnement sur des questions difficiles : deux questions simples ont été lues, et leurs réponses étaient justes.
- La note de Dire (96 sur 100, mesurée le 26 décembre) : pas refaite.
- Superwhisper et Hex en marche : ni micro ni session ici. Ce qui en est dit vient de la lecture des scripts d'Omarchy ; le raccourci propre à Superwhisper
  marche peut-être dans la session Grassfield.
- Une vraie réponse de Claude ou de Codex, et la boîte de `grassfield-ask` : `ask_agent_box.sh` est sauté, aucune boîte n'est possible ici.
- Réglages, Agir et l'écran ont été relus dans le code et par leurs tests, pas à la main ; `usage-audit-2026-12-29.md` l'a fait hier.

**Le banc** : Arch dans un conteneur, Quickshell 0.3.2, Qt 6.12.1, donc pas exactement les versions fixées par la CI. Le modèle vient de l'image officielle
`ai/qwen3.5:4b-q4_K_M` de Docker Hub, sans la partie images, car la bibliothèque d'Ollama n'était pas joignable. Les paquets d'Omarchy ont été comparés à
la somme de contrôle de leur dépôt.

Tests lancés : `search_ask`, `search_say`, `search_say_menu`, `search_text`, `search_explain`, `search_file`, `search_screen`, `search_keep`,
`search_ask_service`, `search_find`, `search_why`, `say_score`, `agent_link`, `ask_agent` (tous passent) ; `ask_agent_box` (sauté).
