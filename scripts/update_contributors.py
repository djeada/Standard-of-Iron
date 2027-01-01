#!/usr/bin/env python3
"""Refresh the project credits from a full checkout, without network access."""

from __future__ import annotations

import html
import json
import re
import subprocess
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOCUMENT = ROOT / "CONTRIBUTORS.md"
ROSTER = ROOT / "ui/qml/contributors.js"

# Public profile names for the project's Git authors. An unknown author is
# credited automatically under their Git name, even without a GitHub account.
PROFILES = {
    "Abhishek": "abhishekmohank",
    "Adam Djellouli": "djeada",
    "Adnan Chougle": "adnanchougle308-ux",
    "Alex Davicenko": "AlexDavicenko",
    "andy": "andyst-dev",
    "Alex Karpov": "wayzzoo",
    "Ansh Chauhan": "Anshieee",
    "Blazze": "blazze-dev",
    "djeada-test": "djeada-test",
    "dywoq": "dywoq",
    "FLUJO": "flujo-app",
    "iswastik3k": "iswastik3k",
    "Jamal": "JamalLyons",
    "Jay": "jay23606",
    "jinshanshan1237": "jinshanshan1237",
    "Jose Toledo": "jtoledo3970",
    "Kesh.": "4onv",
    "Messing777": "Messing777",
    "Nayan Joshi": "nayan2408",
    "surya57596": "surya57596",
    "Xeron1337": "Xeron1337",
    "xml-nya-meow": "xml-nya-meow",
    "Éder": "Esderin",
    "世纪子任": "shijiziren",
}
ALIASES = {login.casefold(): name for name, login in PROFILES.items()}
TOOLS = {
    "copilot-swe-agent[bot]": "GitHub Copilot",
    "Copilot": "GitHub Copilot",
    "github-actions[bot]": "GitHub Actions",
    "OpenCode": "OpenCode",
}


def run_git(*args):
    return subprocess.check_output(
        ["git", *args], cwd=ROOT, encoding="utf-8", errors="replace"
    )


def canonical_name(value):
    name = value.partition("<")[0].strip()
    if name.startswith('"') and name.endswith('"'):
        name = name[1:-1]
    name = name.removeprefix("@").strip()
    if not name or "@" in name:
        return ""
    if name.startswith(("Claude Opus ", "Claude Sonnet ")):
        return "Claude"
    return TOOLS.get(name, ALIASES.get(name.casefold(), name))


def is_tool(name):
    return name.endswith("[bot]") or name in {"Claude", *TOOLS.values()}


def collect(history):
    dates = defaultdict(list)
    for line in history.splitlines():
        date, *authors = line.split("\0")
        # A squash commit can have the same person as author and co-author,
        # sometimes with different spellings. Count each person once per commit.
        for name in set(map(canonical_name, authors)):
            if name:
                dates[name].append(date)
    return dict(sorted(dates.items(), key=lambda item: item[0].casefold()))


def references(markdown):
    links = {}
    for line in markdown.splitlines():
        line = line.strip()
        if line.startswith("|"):
            cells = [s.strip() for s in line.strip("|").split("|")]
            if len(cells) != 6:
                continue
            if re.fullmatch(
                r"https?://\S+|<https?://[^>]+>|\[[^]]+\]\(https?://[^)]+\)", cells[-1]
            ):
                links[canonical_name(html.unescape(cells[0]))] = cells[-1]
    return links


def table(header, rows):
    widths = [max(len(s) for s in column) for column in zip(header, *rows, strict=True)]
    lines = [header, ["-" * n for n in widths], *rows]
    return "\n".join(
        "| " + " | ".join(s.ljust(n) for s, n in zip(row, widths, strict=True)) + " |"
        for row in lines
    )


def work_url(login):
    if not login:
        return ""
    return f"https://github.com/djeada/Standard-of-Iron/commits/main/?author={login}"


def document(dates, links):
    people, tools = [], []
    for name, commits in dates.items():
        label = html.escape(name, quote=False).replace("|", "&#124;")
        stats = [str(len(commits)), min(commits), max(commits)]
        if is_tool(name):
            tools.append([label, *stats])
            continue
        login = PROFILES.get(name)
        profile = f"[@{login}](https://github.com/{login})" if login else ""
        if login:
            stats[0] = f"[{stats[0]}]({work_url(login)})"
        people.append([label, profile, *stats, links.get(name, "")])

    columns = ["Commits", "First commit", "Last commit"]
    lines = [
        "# Project contributors",
        "",
        "Thank you to everyone who has contributed to Standard of Iron.",
        "Each commit counts once per author or credited co-author, including merges.",
        "Select a commit count to see the work GitHub attributes to that account on the main branch.",
        "Run `python3 scripts/update_contributors.py` from a full checkout to refresh this list and the in-game credits.",
        "",
        table(["Contributor", "GitHub", *columns, "Reference"], people),
    ]
    if tools:
        lines.extend(
            [
                "",
                "## Tools credited in Git history",
                "",
                table(["Tool", *columns], tools),
            ]
        )
    return "\n".join(lines) + "\n"


def roster(dates):
    people = []
    for name in dates:
        if is_tool(name):
            continue
        login = PROFILES.get(name, "")
        people.append({"name": name, "login": login, "workUrl": work_url(login)})
    return (
        ".pragma library\n\n"
        "// Generated by scripts/update_contributors.py.\n"
        f"var people = {json.dumps(people, indent=4, ensure_ascii=False)};\n"
    )


def main():
    if run_git("rev-parse", "--is-shallow-repository").strip() == "true":
        raise SystemExit(
            "Use a full Git checkout to avoid dropping earlier contributors."
        )
    history = run_git(
        "log",
        "--format=%as%x00%aN%x00%(trailers:key=Co-authored-by,valueonly,unfold,separator=%x00)",
    )
    dates = collect(history)
    if not any(not is_tool(name) for name in dates):
        raise SystemExit("No contributors found. Keeping the current credits.")
    links = (
        references(DOCUMENT.read_text(encoding="utf-8")) if DOCUMENT.exists() else {}
    )
    DOCUMENT.write_text(document(dates, links), encoding="utf-8")
    ROSTER.write_text(roster(dates), encoding="utf-8")
    print(f"Credited {sum(not is_tool(name) for name in dates)} contributors.")


if __name__ == "__main__":
    main()
