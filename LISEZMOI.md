# Quiz Dash : les questions de ton cours DANS le vrai Geometry Dash

Ce mod Geode met le jeu en pause à 25 %, 50 % et 75 % de chaque niveau (réglable) et pose une
question de ton cours (775 QCM tirés de FlashTube). Bonne réponse : le niveau reprend. Mauvaise réponse :
la correction s'affiche, puis tu recommences le niveau.

## 1. Avant tout
- Geometry Dash (Steam) + **Geode** installé (https://geode-sdk.org). Lance GD une fois : le bouton Geode doit apparaître.
- Le mod est réglé pour **Geode 6.1 / GD 2.2091**. Si ton Geode est en version 5 (GD 2.2081), ouvre `mod.json`
  et remplace `"geode": "6.1.0"` par `"geode": "5.11.2"` et les quatre `"2.2091"` par `"2.2081"`.

## 2. Fabriquer le fichier du mod (gratuit, sans rien installer)
1. Crée un compte sur https://github.com puis un nouveau dépôt (bouton « New »), nom : `QuizDash`.
2. Dans le dépôt : **Add file → Upload files**, et glisse **tout le contenu** du dossier `QuizDash`
   (y compris le dossier `.github`). Clique **Commit changes**.
3. Onglet **Actions** : la construction démarre toute seule (5 à 10 min). Quand c'est vert ✅,
   clique dessus et télécharge **« Quiz Dash (fichier .geode) »** en bas de la page.
4. Dézippe : tu obtiens `flashtube.quiz-dash.geode`.

## 3. Installer
- Steam → clic droit sur Geometry Dash → Gérer → Parcourir les fichiers locaux → dossier `geode` → `mods`.
- Copie `flashtube.quiz-dash.geode` dedans, relance le jeu.

## 4. Réglages (menu Geode → Quiz Dash → ⚙)
- Question tous les … % (par défaut 25)
- Cours : 0 = tous, 1 = Électromagnétisme, 2 = Thermodynamique, … 16 = Séries entières
- Aussi en mode entraînement
- Mauvaise réponse = recommencer (sinon tu continues après la correction)

## Remarques
- Les polices de Geometry Dash n'ont pas d'accents ni de symboles mathématiques : les questions sont écrites
  sans accents et les formules en texte simple (ex. `sqrt(n)`, `d_x f`, `alpha>1`).
- Si la construction GitHub affiche une erreur, copie le message (onglet Actions → l'étape en rouge) et envoie-le-moi.
