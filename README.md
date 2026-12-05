# OCSH — Mini-shell en C

Projet 3 du module Systèmes d'Exploitation. OCSH est un interpréteur de commandes interactif écrit en C sous Linux. Il illustre l'utilisation des appels système `fork`, `execvp`, `waitpid`, `pipe`, `dup2`, `open`, `chdir` et la gestion des signaux.

## 1. Prérequis

- Linux (Ubuntu recommandé)
- GCC et Make

Installation des dépendances sous Ubuntu :

```bash
sudo apt update
sudo apt install build-essential
```

## 2. Compilation et lancement

Depuis le dossier du projet :

```bash
make
./ocsh
```

Lancement d'un script :

```bash
./ocsh examples/demo.ocsh
```

Nettoyage : `make clean`.

Tests automatisés : `make test` ou `./tests.sh`. Le détail des tests est dans `docs/TESTS_VALIDATION.md`.

## 3. Commandes intégrées (builtins)

| OCSH | Rôle | Équivalent / remarque |
|---|---|---|
| `cd [dossier]` / `go [dossier]` | Changer de répertoire | Exécuté dans le processus parent |
| `quit [code]` | Quitter le shell | `exit` |
| `path` | Afficher le répertoire courant | `pwd` |
| `say [texte...]` | Afficher du texte | `echo` |
| `info` / `osinfo` | Afficher l'identification du projet | Texte demandé dans le sujet |
| `past` | Afficher l'historique | `history` |
| `alias` | Lister ou définir un alias | `alias nom=commande` |
| `unalias nom` | Supprimer un alias | — |
| `export NOM=valeur` | Définir une variable d'environnement | `export` |
| `jobs`, `fg`, `bg` | Consulter/reprendre les tâches | Contrôle élémentaire des jobs |

## 4. Alias fournis

| Bash | OCSH |
|---|---|
| `ls` | `list` |
| `cat` | `show` |
| `cp` | `copy` |
| `mv` | `move` |
| `rm` | `del` |
| `mkdir` | `newdir` |
| `touch` | `newfile` |

Exemples : `list -l`, `show fichier.txt`, `copy source.txt copie.txt`.

## 5. Fonctionnalités système

- Commandes externes lancées dans un processus fils avec `fork()` puis `execvp()`.
- Le shell attend la fin des commandes au premier plan avec `waitpid()`.
- Redirections `>`, `>>`, `<` réalisées avec `open()` et `dup2()`.
- Pipeline OCSH `->` réalisé avec `pipe()` et `dup2()`.
- Exécution en arrière-plan avec `&` et récupération du PID dans `$!`.
- Variables `$NOM`, `${NOM}`, `$?`, `$!` et substitution `$(commande)` et backticks.
- Historique des commandes en mémoire pendant la session (`past`).
- Complétion Tabulation des noms de fichiers du répertoire courant dans le terminal interactif.
- Gestion de `SIGINT` et notification `SIGCHLD`.
- Mode script : `./ocsh fichier.ocsh`, avec blocs `if/then/else/fi`, `for/in/do/done` et `while/do/done` (un mot-clé de fermeture par ligne).

## 6. Scripts et complétion

Exécuter `./ocsh examples/control_flow.ocsh` pour voir un exemple de `if`, `for` et `while`. Les mots-clés `then`, `else`, `fi`, `do` et `done` doivent être placés seuls sur leur ligne, sauf `; then` ou `; do` après l'expression d'ouverture. Les conditions sont exécutées comme des commandes externes (par exemple `[ 1 -eq 1 ]`). La complétion Tab proposée est volontairement simple : elle complète les noms du répertoire courant, pas les commandes du `PATH`, et ne gère pas tous les cas de citation.

## 7. Démonstration conseillée

```text
ocsh> list
affiche les fichiers
ocsh> go ..
ocsh> path
affiche le répertoire courant
ocsh> say hello > f.txt
ocsh> show f.txt
hello
ocsh> show f.txt -> wc -l
1
ocsh> sleep 10 &
ocsh> jobs
ocsh> osinfo
Systèmes d’Exploitation -- UIR/ESIN
```

## 8. Limites connues à annoncer honnêtement

Cette version est un mini-shell pédagogique, pas un remplacement complet de Bash. Le découpage prend en charge les guillemets simples/doubles et les opérateurs principaux du sujet, mais ne couvre pas toute la grammaire POSIX (groupes, globbing complet, heredoc, substitution imbriquée complexe). Le mode script prend en charge une forme pédagogique de `if/then/else/fi`, `for/in/do/done` et `while/do/done`, mais pas la grammaire complète de Bash (notamment les blocs complexes sur plusieurs commandes par ligne). La complétion Tab est limitée aux noms de fichiers du répertoire courant. Le contrôle `jobs/fg/bg` reste élémentaire et doit être vérifié sur la machine de soutenance. Les variables sont héritées de l’environnement et `export` les modifie ; il n’y a pas de table complète de variables locales.

Ces limites doivent être testées et expliquées pendant la soutenance, plutôt que de prétendre implémenter des fonctionnalités absentes.
