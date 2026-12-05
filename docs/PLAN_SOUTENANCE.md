# Plan de soutenance — 15 minutes maximum

## Répartition proposée pour 3 étudiants

- Étudiant A (5 min) : architecture, boucle REPL, tokenizer, `fork/exec/wait`.
- Étudiant B (5 min) : builtins, alias, redirections et `dup2`.
- Étudiant C (5 min) : pipes, arrière-plan, signaux, variables, limites et démonstration.

Le sujet indique que l'attribution des rôles CODE/CONCEPT peut être aléatoire : chaque membre doit donc savoir expliquer le code ET les concepts.

## Démonstration en direct

1. `./ocsh` — démarrer le shell.
2. `list` — démontrer un alias.
3. `go ..` puis `path` — démontrer un builtin exécuté dans le processus parent.
4. `say hello > f.txt` puis `show f.txt` — démontrer une redirection.
5. `show f.txt -> wc -l` — démontrer le pipeline.
6. `sleep 10 &`, puis `jobs` — démontrer l'arrière-plan.
7. `osinfo` — démontrer le builtin demandé.
8. `quit` — terminer.

## Questions conceptuelles à maîtriser

- Programme vs processus : le programme est un fichier de code exécutable ; le processus est une instance en cours d'exécution.
- `fork()` : crée un processus fils, copie logique du parent.
- `execvp()` : remplace l'image mémoire du processus courant par le nouveau programme ; le PID reste celui du processus.
- `wait()` / `waitpid()` : récupère l'état du fils et évite qu'il reste zombie.
- Zombie : processus terminé dont le parent n'a pas encore récupéré le statut.
- Orphelin : processus dont le parent a terminé ; il est adopté par un processus système.
- Pourquoi `go` est builtin : `chdir()` doit modifier le répertoire courant du shell lui-même. Dans un fils, le changement disparaîtrait à la fin du fils.
- Pipe : mécanisme IPC (communication inter-processus) fournissant un flux d'octets entre la sortie d'un processus et l'entrée d'un autre.
- `dup2()` : redirige un descripteur, par exemple stdout vers l'extrémité écriture d'un pipe.
- Signaux : notifications asynchrones envoyées à un processus. `SIGINT` correspond généralement à Ctrl+C ; `SIGCHLD` signale un changement d'état d'un fils.
- Appel système : interface contrôlée entre un programme utilisateur et le noyau ; les opérations de processus, fichiers et descripteurs passent par cette frontière.

## À faire avant le dépôt

- Compiler sur la machine de TP avec `make`.
- Exécuter chaque commande de démonstration et corriger les erreurs éventuelles.
- Compléter le rapport avec les noms des membres, groupe de TP et captures réelles.
- Enregistrer `demo.mp4` avec caméra ouverte : cette vidéo doit être filmée par le groupe.
- Déposer code/, README.md, report.pdf et demo.mp4 dans un dépôt GitHub public.
