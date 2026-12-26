#!/bin/bash
# commit_staged.sh "message"   what is staged, as the owner, with the two closing lines
git commit -q --author="$(git log -1 --format='%an <%ae>' f2f3fd7)" -m "$1

Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017tkX24MHyp7VgvMfNQgvh4" && git log -1 --format='%h %s'
