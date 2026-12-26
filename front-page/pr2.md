## What is better now

This prepares release 0.2.0, the first one with `htpd ask`. `CHANGELOG.md` has the list of everything that is new in it.

* The version is 0.2.0 everywhere: the program, the reader for Python, the Claude Code plugin, the entry in the MCP registry, the examples.
* The Claude Code plugin downloads the new program, now also on Arm. On a system without a ready program its message leads to the right page again.
* When the release is published, GitHub puts `htpd-skill.zip` on the release page as well. The last time this was done by hand.
* The packages are built on a fixed Linux image. So a build made later gives the same package, byte for byte, and the checksum that the plugin knows stays right.

## How it was measured

Nothing changes in what the converter and the search write: in the examples only the version and the date are new. The steps of the release were rehearsed: the Python package (built, checked, tried in an empty environment), the skill file, and the package of the program.

## Check

- [x] `make test` and the Python tests pass, the build gives no warning (333 C++ tests, 324 Python tests)
- [x] Every new rule has a test that fails without it
- [x] `docs/FORMAT.md`: no change is needed
- [x] No private documents, no text of documents that may not be published

🤖 Generated with [Claude Code](https://claude.com/claude-code)

https://claude.ai/code/session_017tkX24MHyp7VgvMfNQgvh4
