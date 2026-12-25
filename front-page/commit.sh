#!/bin/bash
# commit.sh "message" files...   in the current folder, as the owner, with the two closing lines
m="$1"; shift; git add -- "$@" && git commit -q --author="$(git log -1 --format='%an <%ae>' f2f3fd7)" -m "$m

Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017tkX24MHyp7VgvMfNQgvh4" && git log -1 --format='%h %s'
