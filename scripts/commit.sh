#!/usr/bin/env bash
# usage: commit.sh MESSAGE_FILE PATH...   commits exactly these paths of the present clone or work tree, with the
# owner as author (docs/ROADMAP.md). TRAILERS: the lines that end each commit message of the present session.
set -e
msg=$1; shift
grep -q '^Co-Authored-By: ' "$msg" || printf '\n%s\n' "${TRAILERS:?set TRAILERS first}" >> "$msg"
git add -- "$@"
git commit -q --author="$(git log -1 --format='%an <%ae>' f2f3fd7)" -F "$msg" -- "$@"
git log -1 --stat --format='%h | %s' | cat
git status --short
