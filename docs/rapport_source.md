# Rapport de projet — OCSH : Mini-shell en C

**Module :** Systèmes d’Exploitation  
**Projet :** Projet 3 — OCSH, mini-shell en C  
**Établissement :** UIR / ESIN  
**Groupe :** VO  
**Membres :** Iliass Mazoz, Hassan Lamsiah, Youness Bouhsain et Hossam Makhlouf  
**Année universitaire :** 2026–2027

## 1. Introduction et objectif

L’objectif est de construire un interpréteur de commandes en langage C qui illustre les mécanismes fondamentaux d’un système d’exploitation. OCSH lit une commande, l’analyse, décide si elle correspond à une commande intégrée ou externe, puis l’exécute. Pour les commandes externes, le shell crée un processus fils et lui demande de charger le programme demandé.

## 2. Architecture

Le programme est organisé autour d’une boucle REPL (*Read–Evaluate–Print Loop*). À chaque itération, il affiche une invite contenant le répertoire courant, lit une ligne, découpe les arguments et les opérateurs, construit une ou plusieurs commandes, puis lance leur exécution.

Les principales fonctions sont :

- `tokenize` : reconnaît les mots, les guillemets et les opérateurs `->`, `>`, `>>`, `<`, `&`.
- `parse_pipeline` : sépare les commandes d’un pipeline et associe les redirections.
- `expand_word` : développe les variables d’environnement, `$?`, `$!` et `$(commande)`.
- `run_builtin` : exécute les commandes internes.
- `execute_pipeline` : crée les pipes et les processus fils, puis attend les commandes au premier plan.
- `run_script` et `exec_script_block` : lisent un fichier et interprètent les blocs pédagogiques `if`, `for` et `while`.
- `read_command_line` et `complete_filename` : lecture interactive et complétion Tab simple des fichiers du répertoire courant.

## 3. Appels système utilisés

### Création et exécution des processus

`fork()` crée un processus fils. Dans le fils, `execvp()` remplace l’image du processus par le programme externe. Si `execvp()` réussit, il ne revient pas. Le parent utilise `waitpid()` pour récupérer le statut de terminaison. Le PID du fils est distinct de celui du parent.

### Redirections

`open()` ouvre le fichier avec les options nécessaires. `dup2()` remplace ensuite le descripteur standard : 0 pour l’entrée et 1 pour la sortie. `>` tronque ou crée le fichier, `>>` ajoute à la fin et `<` lit depuis un fichier.

### Pipes

`pipe()` crée deux descripteurs : lecture et écriture. Pour une chaîne `commande1 -> commande2`, la sortie standard de la première commande est reliée à l’entrée standard de la seconde avec `dup2()`. Les descripteurs inutilisés sont fermés afin d’éviter de conserver inutilement les extrémités du tube.

### Signaux et arrière-plan

`SIGINT` est intercepté pour éviter que Ctrl+C ferme directement le shell. En mode interactif, le terminal est confié au groupe de processus au premier plan puis rendu au shell à la fin. `SIGCHLD` indique qu’un processus fils a changé d’état. Le suffixe `&` lance une commande sans attendre immédiatement sa fin et mémorise son PID de groupe. Les états suspendus peuvent être consultés avec `jobs`, puis repris avec `bg` ou `fg`.

## 4. Commandes et fonctionnalités

Les builtins implémentés sont `go`, `quit`, `path`, `say`, `info`, `osinfo`, `past`, `alias`, `unalias`, `export`, `jobs`, `fg` et `bg`. Les alias initiaux sont `list/ls`, `show/cat`, `copy/cp`, `move/mv`, `del/rm`, `newdir/mkdir` et `newfile/touch`.

Le shell accepte également les commandes externes disponibles dans le `PATH`, les redirections, les pipelines, l’exécution en arrière-plan, les expansions `$NOM`, `${NOM}`, `$?`, `$!` et la substitution simple `$(commande)` et par backticks.

## 5. Tests de validation

Les scénarios suivants ont été exécutés dans l’environnement de développement avec le script automatisé `./tests.sh` :

1. Compilation avec `make` sans erreur.
2. `osinfo` affiche `Systèmes d’Exploitation -- UIR/ESIN`.
3. `say hello > fichier.txt`, puis `show fichier.txt` : vérification de la redirection de sortie.
4. `say hello -> wc -l` : vérification du raccordement pipe ; le résultat attendu est 1.
5. `path` : vérification de l’affichage du répertoire courant.
6. Variables d’environnement et substitution simple `$(commande)` et par backticks.
7. Script `examples/control_flow.ocsh` : branche `if`, itérations `for` et condition `while` fausse.

**À compléter par le groupe :** refaire ces vérifications sur la machine de TP et ajouter des captures réelles. Les résultats de préparation ne remplacent pas les essais dans l’environnement de l’établissement.

## 6. Limites et améliorations possibles

OCSH est un interpréteur pédagogique et non un clone complet de Bash. Les structures `if/for/while` sont une implémentation simplifiée : les blocs doivent respecter les mots-clés dédiés et ne couvrent pas la grammaire complète de Bash. La complétion Tab porte uniquement sur les noms de fichiers du répertoire courant. Il n’y a pas de heredoc, de globbing complet, de groupes de commandes ni de complétion des commandes du `PATH`. La gestion des tâches reste élémentaire et doit être testée sur la distribution Linux utilisée pour la soutenance. La substitution de commandes et les expansions ne reproduisent pas toutes les règles POSIX de citation.

Les améliorations possibles seraient l’ajout d’un parseur syntaxique POSIX plus complet, d’une vraie table de variables locales, de la complétion des commandes du `PATH` et d’un contrôle des tâches interactif plus robuste.

## 7. Conclusion

Ce projet met en pratique la frontière entre l’espace utilisateur et le noyau. Il montre comment un shell peut lancer des processus, remplacer leur image, attendre leur terminaison, rediriger les flux standards et faire communiquer des processus au moyen de pipes. Les commandes intégrées illustrent également pourquoi certaines opérations, comme le changement de répertoire, doivent être exécutées dans le processus du shell.
