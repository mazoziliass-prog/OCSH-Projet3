#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
make clean >/dev/null
make
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# Builtin, alias, redirections et pipeline.
out=$(printf 'osinfo\nlist\nsay hello > %s/message.txt\nshow %s/message.txt\nshow %s/message.txt -> wc -l\nquit\n' "$TMP" "$TMP" "$TMP" | ./ocsh)
grep -q 'Systèmes d’Exploitation -- UIR/ESIN' <<<"$out"
grep -q 'hello' <<<"$out"
grep -q '1' <<<"$out"

# Builtins cd/go agissent bien sur le shell parent et l'historique reste consultable.
out=$(printf 'cd %s\npath\ncd ..\ncd %s\ngo ..\nsay entree-historique\npast\nquit\n' "$TMP" "$TMP" | ./ocsh)
grep -q "$TMP" <<<"$out"
grep -q 'entree-historique' <<<"$out"

# Variables et substitution.
out=$(printf 'export OCSH_TEST=ok\nsay $OCSH_TEST\nsay $(printf sub-ok)\nsay `printf backtick-ok`\nfalse\nsay status=$?\nquit\n' | ./ocsh)
grep -q 'ok' <<<"$out"
grep -q 'sub-ok' <<<"$out"
grep -q 'backtick-ok' <<<"$out"
grep -q 'status=1' <<<"$out"

# Structures de contrôle dans un script.
out=$(./ocsh examples/control_flow.ocsh)
grep -q 'La condition est vraie' <<<"$out"
grep -q 'La branche else fonctionne' <<<"$out"
if grep -q 'Erreur: branche incorrecte' <<<"$out"; then echo 'FAIL: branche if incorrecte' >&2; exit 1; fi
grep -q 'Couleur: rouge' <<<"$out"
grep -q 'Couleur: vert' <<<"$out"
grep -q 'Couleur: bleu' <<<"$out"
grep -q 'Fin du script' <<<"$out"
if grep -q 'Cette ligne ne doit pas apparaitre' <<<"$out"; then
  echo 'FAIL: while false a execute son corps' >&2; exit 1
fi

# Redirection d'entree, ajout et reaping d'un processus d'arriere-plan.
printf 'alpha\nbeta\n' > "$TMP/input.txt"
out=$(printf 'show < %s/input.txt -> wc -l\nsay first > %s/output.txt\nsay second >> %s/output.txt\nshow %s/output.txt\nsleep 0.1 &\nsleep 0.2\njobs\nquit\n' "$TMP" "$TMP" "$TMP" "$TMP" | ./ocsh)
grep -q '2$' <<<"$out"
grep -q 'first' <<<"$out"; grep -q 'second' <<<"$out"
if grep -q 'Running' <<<"$out"; then echo 'FAIL: job termine encore marque Running' >&2; exit 1; fi

# Fichier d'exemple historique (lignes simples).
out=$(./ocsh examples/demo.ocsh)
grep -q 'Systèmes d’Exploitation -- UIR/ESIN' <<<"$out"

printf 'PASS: compilation, builtins, alias, redirections, pipe, variables, substitutions $() et backticks, redirection d’entree/append, arrière-plan et scripts if/for/while\n'
