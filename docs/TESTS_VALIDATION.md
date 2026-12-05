# Validation technique OCSH

## Tests automatisés

Lancer depuis la racine :

```bash
make clean
make
./tests.sh
```

Le script automatise les vérifications suivantes :

- compilation GCC avec `-Wall -Wextra -Wpedantic` ;
- builtin `osinfo` et alias `list` / `show` ;
- redirections de sortie `>` et ajout `>>` ;
- redirection d'entrée `<` ;
- pipeline personnalisé `->` ;
- variables d'environnement, `$!` et substitution `$(...)` ;
- exécution de script avec `if/else`, `for` et `while` ;
- exécution en arrière-plan et récupération des tâches terminées.

## Vérifications interactives effectuées dans un terminal pseudo-TTY

- complétion Tab d'un préfixe de nom de fichier dans le répertoire courant ;
- Ctrl+C interrompt le programme au premier plan sans fermer OCSH ;
- Ctrl+Z suspend un programme au premier plan ;
- `jobs` affiche le travail suspendu ;
- `bg` le reprend en arrière-plan ;
- `fg` le reprend au premier plan et attend sa fin.

## À refaire obligatoirement sur la machine de TP

Les résultats ci-dessus ont été vérifiés dans l'environnement de développement de préparation. Le groupe doit refaire `make`, `./tests.sh` et la démonstration interactive sur la distribution Linux utilisée en TP, puis conserver des captures réelles. Vérifier également les versions GCC, les droits d'exécution et la disponibilité des commandes externes (`ls`, `cat`, `wc`, `sleep`, `test` / `[`).
