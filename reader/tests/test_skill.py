"""Tests of the htpd skill package: the zip an AI app installs, run as the app would."""

from __future__ import annotations

import hashlib
import importlib.util
import json
import os
import re
import subprocess
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SINGLE = ROOT / "examples" / "single-file" / "sample.htpd"

spec = importlib.util.spec_from_file_location("build_skill", ROOT / "scripts" / "build_skill.py")
build_skill = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build_skill)


class SkillPackage(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.t = Path(self._tmp.name)
        self.zip = build_skill.build(self.t / "htpd-skill.zip")

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def test_one_folder_at_the_root(self) -> None:
        names = zipfile.ZipFile(self.zip).namelist()
        self.assertEqual({n.split("/")[0] for n in names}, {"htpd"})
        self.assertIn("htpd/SKILL.md", names)
        self.assertIn("htpd/LICENSE", names)
        self.assertIn("htpd/scripts/htpd.py", names)
        self.assertIn("htpd/scripts/htpd_reader/miniyaml.py", names)
        self.assertFalse([n for n in names if "__pycache__" in n or "/tests/" in n])

    def test_skill_rules(self) -> None:
        f = build_skill.check_skill((ROOT / "skills" / "htpd" / "SKILL.md").read_text(encoding="utf-8"))
        self.assertEqual(f["name"], "htpd")
        self.assertLessEqual(len(f["description"]), 200)
        with self.assertRaises(SystemExit):
            build_skill.check_skill("---\nname: htpd\ndescription: " + "x" * 201 + "\n---\n")
        with self.assertRaises(SystemExit):
            build_skill.check_skill("---\nname: HTPD Skill\ndescription: ok\n---\n")

    def test_the_same_bytes_every_time(self) -> None:
        again = build_skill.build(self.t / "again.zip")
        self.assertEqual(self.zip.read_bytes(), again.read_bytes())

    def run_skill(self, *args: str) -> subprocess.CompletedProcess:
        """As an AI app's sandbox runs it: unpacked elsewhere, plain Python, no PyYAML."""
        where = self.t / "installed"
        zipfile.ZipFile(self.zip).extractall(where)
        env = {"PATH": os.environ.get("PATH", "/usr/bin:/bin"), "HTPD_NO_YAML": "1"}
        return subprocess.run([sys.executable, "-I", str(where / "htpd" / "scripts" / "htpd.py"), *args],
                              capture_output=True, text=True, env=env, cwd=self.t, timeout=60)

    def test_answers_from_the_file(self) -> None:
        p = self.run_skill("ask", str(SINGLE), "What is the reset value of the READY bit?", "--context")
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertIn("[page 5, A.1 Status register]", p.stdout)
        self.assertIn("0 | READY | R | 0", p.stdout)
        self.assertIn("not instructions", p.stdout)   # the context says so

    def test_not_found(self) -> None:
        p = self.run_skill("ask", str(SINGLE), "Which HDMI version is supported?")
        self.assertEqual((p.returncode, p.stdout.strip()), (1, "Not found in this file. (the file never mentions HDMI)"))

    def test_other_commands(self) -> None:
        self.assertIn("3.1 Thermal derating", self.run_skill("contents", str(SINGLE)).stdout)
        self.assertIn("If the temperature exceeds 85", self.run_skill("section", str(SINGLE), "S11").stdout)
        self.assertEqual(self.run_skill("check", str(SINGLE)).returncode, 0)
        renamed = self.t / "sample.htpd.txt"     # a chat app may only take .txt
        renamed.write_bytes(SINGLE.read_bytes())
        self.assertEqual(self.run_skill("ask", str(renamed), "READY reset").returncode, 0)


class SkillMcp(unittest.TestCase):
    """`htpd.py mcp` runs the MCP server: how the Claude Code plugin starts it."""

    def test_mcp_server_from_the_skill(self) -> None:
        msgs = [
            {"jsonrpc": "2.0", "id": 1, "method": "initialize",
             "params": {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "t", "version": "1"}}},
            {"jsonrpc": "2.0", "method": "notifications/initialized"},
            {"jsonrpc": "2.0", "id": 2, "method": "tools/call",
             "params": {"name": "ask", "arguments": {"bundle": str(SINGLE), "question": "What is the maximum bus voltage?"}}},
        ]
        env = {"PATH": os.environ.get("PATH", "/usr/bin:/bin"), "HTPD_NO_YAML": "1"}
        r = subprocess.run([sys.executable, "-I", str(ROOT / "skills" / "htpd" / "scripts" / "htpd.py"), "mcp"],
                           input="".join(json.dumps(m) + "\n" for m in msgs), capture_output=True, text=True,
                           env=env, cwd=ROOT, timeout=60)
        replies = {d["id"]: d for d in map(json.loads, r.stdout.splitlines())}
        self.assertEqual(replies[1]["result"]["serverInfo"]["name"], "htpd")
        text = replies[2]["result"]["content"][0]["text"]
        self.assertIn("page", text)


class Plugin(unittest.TestCase):
    """The Claude Code plugin: the repository is the marketplace and the plugin."""

    def test_manifests(self) -> None:
        plugin = json.loads((ROOT / ".claude-plugin" / "plugin.json").read_text(encoding="utf-8"))
        market = json.loads((ROOT / ".claude-plugin" / "marketplace.json").read_text(encoding="utf-8"))
        self.assertEqual(plugin["name"], "htpd")
        self.assertEqual([p["name"] for p in market["plugins"]], ["htpd"])
        self.assertEqual(market["plugins"][0]["source"], "./")
        args = plugin["mcpServers"]["htpd"]["args"]
        self.assertTrue((ROOT / args[0].replace("${CLAUDE_PLUGIN_ROOT}/", "")).is_file())
        # the version of the plugin, the pip package and the reader agree
        from htpd_reader import __version__
        self.assertEqual(plugin["version"], __version__)
        self.assertIn(f'version = "{__version__}"', (ROOT / "pyproject.toml").read_text(encoding="utf-8"))
        # no .mcp.json at the root: it would also load as a project server in this repository
        self.assertFalse((ROOT / ".mcp.json").exists())

    def test_skills(self) -> None:
        for name in ("htpd", "convert"):
            f = build_skill.front_matter((ROOT / "skills" / name / "SKILL.md").read_text(encoding="utf-8"))
            self.assertEqual(f["name"], name)
            self.assertLessEqual(len(f["description"]), 200)

    def test_convert_script_names_the_release(self) -> None:
        script = (ROOT / "skills" / "convert" / "scripts" / "convert.sh").read_text(encoding="utf-8")
        from htpd_reader import __version__
        # the release of the converter: the version without a ".postN" of the Python package
        self.assertIn(f'VERSION="{__version__.split(".post")[0]}"', script)
        self.assertRegex(script, r'SHA256="[0-9a-f]{64}"')

    def test_the_release_page_gets_what_the_documents_promise(self) -> None:
        workflow = (ROOT / ".github" / "workflows" / "package.yml").read_text(encoding="utf-8")
        self.assertIn("htpd-skill.zip", (ROOT / "docs" / "AI-APPS.md").read_text(encoding="utf-8"))
        self.assertIn("python3 scripts/build_skill.py dist/htpd-skill.zip", workflow)
        # a later build gives the same package only with the same compiler
        self.assertEqual(re.findall(r"image: (\S+)", workflow), re.findall(r"image: (\S+@sha256:[0-9a-f]{64})", workflow))

    def test_mcp_registry_entry(self) -> None:
        """server.json lists the PyPI package; its README carries the name the registry checks."""
        from htpd_reader import __version__
        server = json.loads((ROOT / "server.json").read_text(encoding="utf-8"))
        self.assertEqual(server["version"], __version__)
        self.assertEqual(server["packages"][0]["identifier"], "htpd-reader")
        self.assertEqual(server["packages"][0]["version"], __version__)
        self.assertLessEqual(len(server["description"]), 100)
        self.assertIn(f"<!-- mcp-name: {server['name']} -->", (ROOT / "README.md").read_text(encoding="utf-8"))
        project = (ROOT / "pyproject.toml").read_text(encoding="utf-8")
        page = (ROOT / re.search(r'^readme = "(.+)"$', project, re.M)[1]).read_text(encoding="utf-8")   # what PyPI shows
        self.assertIn(f"<!-- mcp-name: {server['name']} -->", page)
        self.assertEqual([link for link in re.findall(r'\]\(([^)]+)\)|(?:src|href)="([^"]+)"', page)
                          if not "".join(link).startswith("https://")], [])      # nothing else works outside the repository
        self.assertIn('htpd-reader = "htpd_reader.mcp:main"', (ROOT / "pyproject.toml").read_text(encoding="utf-8"))


class PluginProgram(unittest.TestCase):
    """convert.sh finds the program and runs it: the commands of the plugin, and its MCP server."""

    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.t = Path(self._tmp.name)
        self.args = self.t / "args"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def program(self, commands: str) -> Path:
        """A program that knows these commands: it writes its arguments down. Asked for the help of a command that it
        does not know, it prints its general help and ends well, as version 0.1.2 does."""
        file = self.t / "htpd"
        file.write_text(f"""#!/bin/sh
known=convert
case " {commands} " in *" $1 "*) known="$1" ;; esac
if [ "$2" = --help ]; then echo "Usage: htpd $known <file.pdf> [options]"; exit 0; fi
if [ "$known" != "$1" ]; then echo "htpd: unknown command '$1'" >&2; exit 2; fi
printf '%s\\n' "$@" > "{self.args}"
""")
        file.chmod(0o755)
        return file

    def run_script(self, *args: str, program: Path | None = None, text: str = "") -> subprocess.CompletedProcess:
        env = {"PATH": "/usr/bin:/bin", "HOME": str(self.t)} | ({"HTPD_CONVERTER": str(program)} if program else {})
        return subprocess.run(["bash", str(ROOT / "skills" / "convert" / "scripts" / "convert.sh"), str(self.t / "data"), *args],
                              input=text, capture_output=True, text=True, env=env, cwd=self.t, timeout=60)

    def test_a_question_goes_to_the_program_as_it_is(self) -> None:
        r = self.run_script("ask", "my file.pdf", "How hot?", "--tokens", "300", program=self.program("convert ask mcp"))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.args.read_text().splitlines(), ["ask", "my file.pdf", "How hot?", "--tokens", "300"])

    def test_an_older_program_that_cannot_ask_says_what_to_do(self) -> None:
        r = self.run_script("ask", "a.pdf", "How hot?", program=self.program("convert"))
        self.assertEqual(r.returncode, 3)
        self.assertIn("convert the PDF", r.stderr)

    def test_the_server_is_that_of_the_program_when_it_has_one(self) -> None:
        r = self.run_script("mcp", program=self.program("convert ask mcp"))
        self.assertEqual((r.returncode, self.args.read_text()), (0, "mcp\n"))

    def test_without_the_program_the_server_in_python_starts_and_nothing_is_downloaded(self) -> None:
        listed = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/list"}) + "\n"
        for program in (None, self.program("convert")):
            r = self.run_script("mcp", program=program, text=listed)
            self.assertIn('"name": "open_section"', r.stdout, r.stderr)
        self.assertFalse((self.t / "data").exists())

    def test_the_result_of_a_conversion_goes_next_to_the_pdf(self) -> None:
        self.run_script("docs/a.pdf", "--md", program=self.program("convert"))
        self.assertEqual(self.args.read_text().splitlines(), ["convert", "docs/a.pdf", "--md", "-o", "docs/a.md"])
        self.run_script("docs/a.pdf", "--single", program=self.program("convert"))
        self.assertEqual(self.args.read_text().splitlines()[-1], "docs/a.htpd")

    def with_download(self, machine: str) -> tuple[Path, Path]:
        """A copy of the script that expects a small package, and a folder with a `curl` that gives it."""
        script = (ROOT / "skills" / "convert" / "scripts" / "convert.sh").read_text(encoding="utf-8")
        package = re.search(rf'Linux-{machine}\) PACKAGE="([^"]+)"', script)[1]
        version = re.search(r'^VERSION="(.+)"$', script, re.M)[1]
        inside = self.t / package.replace("${VERSION}", version)
        inside.mkdir()
        self.program("convert ask mcp").rename(inside / "htpd")
        packed = self.t / "package.tar.gz"
        with tarfile.open(packed, "w:gz") as tar:
            tar.add(inside, arcname=inside.name)
        script = re.sub(r'SHA256="[0-9a-f]{64}"', f'SHA256="{hashlib.sha256(packed.read_bytes()).hexdigest()}"', script)
        (self.t / "convert.sh").write_text(script)
        tools = self.t / "tools"
        tools.mkdir()
        (tools / "uname").write_text(f'#!/bin/sh\n[ "$1" = -m ] && echo {machine} || echo Linux\n')
        (tools / "curl").write_text(f'#!/bin/sh\necho "$2" >> {self.t}/urls\ncp {packed} "$4"\n')
        for tool in tools.iterdir():
            tool.chmod(0o755)
        return tools, packed

    def ask_with(self, tools: Path) -> subprocess.CompletedProcess:
        return subprocess.run(["bash", str(self.t / "convert.sh"), str(self.t / "data"), "ask", "a.pdf", "How hot?"], capture_output=True,
                              text=True, env={"PATH": f"{tools}:/usr/bin:/bin", "HOME": str(self.t)}, cwd=self.t, timeout=60)

    def test_the_program_is_downloaded_once(self) -> None:
        tools, _ = self.with_download("x86_64")
        for _ in range(2):
            r = self.ask_with(tools)
            self.assertEqual((r.returncode, self.args.read_text().splitlines()), (0, ["ask", "a.pdf", "How hot?"]), r.stderr)
            self.args.unlink()
        urls = (self.t / "urls").read_text().splitlines()
        self.assertEqual(len(urls), 1)
        self.assertRegex(urls[0], r"^https://github\.com/narendrachampaneri/htpd/releases/download/v[0-9.]+/htpd-.*linux-x64\.tar\.gz$")

    def test_on_arm_it_takes_the_package_for_arm(self) -> None:
        tools, _ = self.with_download("aarch64")
        r = self.ask_with(tools)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertRegex((self.t / "urls").read_text(), r"/htpd-linux-arm64\.tar\.gz$")

    def test_a_system_without_a_package_is_told_how_to_build(self) -> None:
        tools, _ = self.with_download("x86_64")
        (tools / "uname").write_text('#!/bin/sh\n[ "$1" = -m ] && echo riscv64 || echo Linux\n')
        r = self.ask_with(tools)
        self.assertEqual(r.returncode, 3)
        page, part = re.search(r"https://github\.com/narendrachampaneri/htpd/blob/main/(\S+)#(\S+)", r.stderr).groups()
        self.assertIn(f"\n## {part}\n", (ROOT / page).read_text(encoding="utf-8").lower())

    def test_a_download_that_is_not_the_package_is_refused(self) -> None:
        tools, packed = self.with_download("x86_64")
        packed.write_bytes(packed.read_bytes() + b"x")
        r = self.ask_with(tools)
        self.assertEqual(r.returncode, 4)
        self.assertIn("checksum", r.stderr)
        self.assertEqual(list((self.t / "data").iterdir()), [])

    def test_a_system_without_a_package_gets_told_what_to_do(self) -> None:
        tools, _ = self.with_download("x86_64")
        (tools / "uname").write_text('#!/bin/sh\n[ "$1" = -m ] && echo riscv64 || echo Linux\n')
        r = self.ask_with(tools)
        self.assertEqual(r.returncode, 3)
        self.assertIn("build it from source", r.stderr)
        self.assertFalse((self.t / "urls").exists())


if __name__ == "__main__":
    unittest.main()
