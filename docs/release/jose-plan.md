# Le plan de José

**Le plan en vigueur du lot 14.** José est l'IA du système (Q-175), et le propriétaire veut tout ce plan **avant la 1.0** (Q-176, 30 décembre 2026). Ce document dit ce que
José fait déjà, ce que José devient, et dans quel ordre. Les règles restent celles du cahier § 6.15 et de l'ADR-0094. Chaque étape qui envoie ou lit quelque chose
de nouveau commence par un ADR et finit par une relecture de sécurité (R12). Le détail du § 2 et les points du § 5 restent à confirmer.

## 1. Ce qui est décidé

| N° | Décision |
|---|---|
| Q-81 | Le modèle propose, seule la personne lance. |
| Q-82 | Une partie qui rate son seuil ou sa relecture de sécurité ne sort pas. |
| Q-174 | José peut s'appuyer sur les abonnements Claude et Codex de la personne. On prépare sans attendre les deux sociétés ; un refus désactive le service. |
| Q-175 | L'IA du système s'appelle José : un nom, pas un personnage. |
| Q-176 | Tout ce plan passe avant la 1.0. Q-82 vaut toujours : une étape qui rate est laissée de côté, la 1.0 ne l'attend pas. |

**Ce qui ne change pas** : pas d'écoute permanente, donc pas de mot d'appel ; pas de lecture continue de l'écran ; la destination est écrite et le texte visible avant
l'envoi ; jamais de suppression, d'envoi de message, de changement de réseau ni d'extinction ; rien ne tourne au repos (P1).

## 2. L'interface de José

**Avis : oui, José a besoin d'un panneau.** Aujourd'hui, tout se passe dans la Recherche. La fermer arrête la réponse, il n'y a pas de question de suite, et la voix
n'a nulle part où montrer ce qu'elle a compris.

**Ce que je propose**, à dessiner avant tout code :
- **Un panneau, pas une app.** Il monte du bas de l'écran, au centre, au-dessus du Dock, en Brume. Il ne prend pas la place de la fenêtre ouverte.
- **La ligne d'horizon est son signe** (Q-53). Elle suit la voix pendant l'écoute, avance pendant l'attente et se pose quand la réponse est là. Un mot dit toujours
  l'état, sans première personne : « Écoute », « Attente », « Rien n'est encore fait ».
- **Une touche.** Un appui ouvre le panneau pour écrire ; la maintenir ouvre le micro, la relâcher le ferme. La touche est à choisir.
- **Ce qu'il montre** : la question, la réponse ou la liste d'actions, qui répond et où part le texte, puis les boutons (Copier, Coller, Exécuter, Tout annuler).
- **On peut travailler pendant qu'il répond.** Le panneau se réduit à sa ligne et se rouvre quand la réponse est prête.
- **La Recherche reste.** Ses lignes « Demander à José » et « Dire à José » ouvrent ce panneau au lieu de la vue de détail.

Ni visage, ni orbe, ni dégradé, ni étincelle. Mouvement réduit, contraste renforcé, clavier seul et lecteur d'écran sont dessinés en même temps.

**Ce que cela modifie** : l'ADR-0094 D-1 (« no chat application »), D-9 (une ligne dans la Recherche) et A4 (la question de suite). Le cahier § 6.15 reçoit la forme
du panneau.

## 3. Ce que José sait faire, et jusqu'où aller

Le propriétaire veut que José puisse aller aussi loin que l'assistant de macOS 27. La liste des besoins vient d'articles de presse, lus en extraits le 30 décembre ;
elle dit **quoi**, jamais **comment** : la forme et les limites sont celles de Grassfield.

| Besoin | José aujourd'hui | Ce qu'on ajoute | La limite |
|---|---|---|---|
| Poser une question | Oui, avec Ollama, Claude ou Codex | Le panneau | La destination est écrite |
| Continuer la conversation | Non | La question de suite, en mémoire | Garder l'historique : au choix, 7 jours, sur l'ordinateur |
| Partir d'un texte sélectionné | Non, il faut le copier | Une touche, dans toutes les apps | Montré en entier avant l'envoi |
| Comprendre l'écran | Une zone que la personne dessine | La fenêtre active, à la demande | Une image à la fois, montrée avant |
| Agir sur le système | Apparence, son, Calme, Éclairage nocturne, médias, fenêtres, ouvrir une app | Claude et Codex pour Dire, s'ils passent la mesure | Liste montrée avant, Tout annuler |
| Agir dans les apps | Non | Les commandes des apps Grassfield d'abord ; les menus des autres quand un modèle réussit (67 sur 100, il en faut 95) | Rien qui supprime ou envoie |
| Trouver un fichier et l'interroger | Oui, par contenu, date et type | Depuis Fichiers et la Visionneuse | Seuls les passages montrés partent |
| Parler | La dictée, avec Voxtype | Maintenir une touche et parler ; la dictée d'Omarchy 4.6 | La voix ne quitte pas l'ordinateur avec un outil local |
| Répondre à voix haute | Non | Une voix locale, éteinte d'origine | Une dépendance à choisir, donc un ADR |
| Enchaîner des actions | Une commande gardée, avec sa touche | Un déclencheur : une heure, un écran branché | Marche sans modèle |
| Connaître les affaires de la personne | Non | Messages, Mémos, Le Fil, sur demande ; l'agenda quand il existera | Modèle de l'ordinateur seulement |
| Choisir qui répond | Oui | Un choix par demande, dans le panneau | Jamais de changement silencieux |
| Appeler José à la voix, sans touche | Non | Rien | Il faudrait un micro toujours ouvert |
| Retrouver ses conversations sur tous ses appareils | Non | Rien pour l'instant | Il faudrait un compte |

## 4. L'ordre

Une étape à la fois, sauf celles qui ne se touchent pas. **D'abord**, corriger, mesurer et dessiner :

| # | Étape | Finie quand | État |
|---|---|---|---|
| 1 | Demander répond tout de suite, et le bon modèle est pris (IA-01, IA-03, IA-04) | les essais jouent un modèle qui raisonne | fait ; reste la relecture R12 |
| 2 | José a son nom (Q-175) | la Recherche, Réglages et la page de confidentialité le disent | fait ; restent les captures |
| 3 | La dictée d'Omarchy 4.6 (IA-02) | une phrase dictée arrive dans la Recherche sur un Omarchy neuf | corrigé ; reste l'essai avec un micro, sur la machine du propriétaire |
| 4 | Claude et Codex mesurés pour « Dire à José » | 100 phrases par service, avec le temps de réponse, sur la machine du propriétaire | à faire |
| 5 | Le compte Codex choisi (IA-05), puis IA-06, IA-08, IA-09, IA-10 | chaque constat a son essai | à faire ; IA-07 attend le propriétaire |
| 6 | La maquette du panneau : écrire, parler, attendre, répondre, proposer des actions, échouer | le propriétaire l'accepte, en clair et en sombre, à 1366 × 768 | dessinée le 30 décembre (canevas « José, le panneau ») ; attend le propriétaire |

**Ensuite**, construire. L'étape 7 peut commencer avant que la maquette soit acceptée ; l'étape 8 l'attend :

| # | Étape | Finie quand |
|---|---|---|
| 7 | **Le socle** : le chemin commun entre les apps et le modèle, et chaque service qui s'éteint d'un seul endroit | un service éteint disparaît partout, et le reste marche |
| 8 | **Le panneau**, au clavier, avec la question de suite | 95 % des ouvertures en 300 ms, comme la Recherche (Q-166) ; rien au repos |
| 9 | **Le texte sélectionné et la touche pour parler** | la liste des apps essayées est écrite, avec celles où cela ne marche pas |
| 10 | **Fichiers, la Visionneuse, le Terminal** : interroger, résumer, expliquer une erreur, écrire une commande sans la lancer | aucune commande n'est lancée sans la personne |
| 11 | **Agir dans les apps Grassfield**, puis dans les menus des autres | 95 phrases sur 100, pour chaque modèle |
| 12 | **Les déclencheurs** | une automatisation se lit, se corrige et s'arrête |
| 13 | **La réponse à voix haute** | une voix française et une anglaise, locales |
| 14 | **Les affaires de la personne** : Messages, Mémos, Le Fil, puis l'agenda | rien ne quitte l'ordinateur ; relecture de sécurité dédiée |

**Ce que cela coûte.** La 1.0 sort plus tard : la journée de preuve, les mesures de vitesse et les essais sur du matériel viennent après l'étape 14, ou après la dernière
étape gardée. L'agenda demande une app et un compte que Grassfield n'a pas : c'est la partie la plus longue, et la première à laisser de côté si le temps manque.

## 5. Ce qui attend le propriétaire

1. **Le panneau** : le principe du § 2, avant la maquette.
2. **Textes et documents** ouverts à Claude et à Codex, après avoir été montrés. Conseil : oui.
3. **Messages, notifications et mémos** gardés à un modèle de l'ordinateur. Conseil : oui.
4. **La consigne « réponds brièvement »** pour le modèle de l'ordinateur (IA-07). Conseil : oui.
5. **Une clé d'API dans Grassfield**. Conseil : non, tant qu'Anthropic n'a pas répondu.

## 6. Ce qui n'est pas vérifié

- Le détail de l'assistant de macOS 27 : des extraits d'articles, qui ne disent pas tous la même chose, et aucune page ouverte.
- Le texte sélectionné et la touche maintenue dans une vraie session Hyprland.
- La vitesse et la justesse de Claude et de Codex pour « Dire à José ».
