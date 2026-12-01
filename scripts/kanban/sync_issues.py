#!/usr/bin/env python3
"""Create the roadmap issues (scripts/kanban/issues.json) on GitHub and add them to the Project board.

Requirements: the GitHub CLI, logged in with project scope:
    gh auth login
    gh auth refresh -s project

Usage:
    scripts/kanban/sync_issues.py --dry-run           # print what would happen
    scripts/kanban/sync_issues.py                     # do it (auto-detects the project)
    scripts/kanban/sync_issues.py --project 1         # choose the project number explicitly

The script is idempotent: issues whose title already exists (open or closed) are reused,
labels are created with --force, and existing sub-issue links are ignored.
"""

import argparse
import json
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent


class Gh:
    def __init__(self, dry_run: bool):
        self.dry_run = dry_run

    def run(self, *args: str, mutate: bool = True, check: bool = True) -> str:
        if mutate and self.dry_run:
            print("  [dry-run] gh " + " ".join(args))
            return ""
        result = subprocess.run(["gh", *args], capture_output=True, text=True)
        if check and result.returncode != 0:
            raise RuntimeError(f"gh {' '.join(args)} failed:\n{result.stderr.strip()}")
        return result.stdout

    def json(self, *args: str, mutate: bool = True):
        out = self.run(*args, mutate=mutate)
        return json.loads(out) if out.strip() else None


def detect_repo(gh: Gh) -> str:
    return gh.json("repo", "view", "--json", "nameWithOwner", mutate=False)["nameWithOwner"]


def existing_issues(gh: Gh, repo: str) -> dict:
    """title -> issue JSON (REST), including closed issues and excluding pull requests."""
    out = gh.run("api", "--paginate", f"repos/{repo}/issues?state=all&per_page=100", mutate=False)
    issues = {}
    # --paginate concatenates JSON arrays; decode them one after another.
    decoder, pos = json.JSONDecoder(), 0
    while pos < len(out):
        while pos < len(out) and out[pos].isspace():
            pos += 1
        if pos >= len(out):
            break
        page, pos = decoder.raw_decode(out, pos)
        for issue in page:
            if "pull_request" not in issue:
                issues.setdefault(issue["title"], issue)
    return issues


def normalise(name: str) -> str:
    return "".join(ch for ch in name.lower() if ch.isalnum())


class Project:
    """Thin wrapper over `gh project` for adding items and setting the Status field."""

    def __init__(self, gh: Gh, owner: str, number: int):
        self.gh, self.owner, self.number = gh, owner, number
        view = gh.json("project", "view", str(number), "--owner", owner, "--format", "json", mutate=False)
        self.id = view["id"]
        fields = gh.json("project", "field-list", str(number), "--owner", owner, "--format", "json",
                         mutate=False)["fields"]
        status = next((f for f in fields if f["name"] == "Status"), None)
        self.status_field = status["id"] if status else None
        # Normalise option names so "To do", "Todo" and "to-do" all match.
        self.options = {normalise(o["name"]): o["id"] for o in (status or {}).get("options", [])}
        print(f"Project #{number} '{view.get('title')}', status options: {list(self.options) or 'none'}")

    def find_item(self, url: str):
        """The board item for an issue URL (projects with auto-add put new issues there themselves)."""
        listing = self.gh.json("project", "item-list", str(self.number), "--owner", self.owner,
                               "--format", "json", "--limit", "1000", mutate=False)
        for item in (listing or {}).get("items", []):
            if (item.get("content") or {}).get("url") == url:
                return item
        return None

    def add(self, url: str, status: str, only_if_empty: bool = False):
        """Puts the issue on the board and sets its Status column.

        only_if_empty: keep the column the item already has (used on re-runs so manual moves stick).
        """
        try:
            item = self.gh.json("project", "item-add", str(self.number), "--owner", self.owner,
                                "--url", url, "--format", "json")
        except RuntimeError as error:
            if "already exists" not in str(error):
                raise
            item = self.find_item(url)
        if self.gh.dry_run or not item:
            return
        if only_if_empty:
            existing = item.get("status") or (self.find_item(url) or {}).get("status")
            if existing:
                return
        option = self.options.get(normalise(status)) or self.options.get("todo")
        if option is None:
            print(f"  warning: no '{status}' or 'Todo' column; leaving the status empty")
        elif self.status_field:
            self.gh.run("project", "item-edit", "--id", item["id"], "--project-id", self.id,
                        "--field-id", self.status_field, "--single-select-option-id", option)


def pick_project(gh: Gh, owner: str, requested):
    if requested is not None:
        return requested
    projects = gh.json("project", "list", "--owner", owner, "--format", "json", mutate=False)["projects"]
    open_projects = [p for p in projects if not p.get("closed")]
    if len(open_projects) == 1:
        return open_projects[0]["number"]
    names = ", ".join(f"#{p['number']} {p['title']}" for p in open_projects) or "none"
    sys.exit(f"Can't choose a project automatically (found: {names}). Pass --project N.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--dry-run", action="store_true", help="print the actions without changing anything")
    parser.add_argument("--repo", help="owner/name (default: the current repository)")
    parser.add_argument("--project", type=int, help="project number (default: the owner's only open project)")
    parser.add_argument("--no-project", action="store_true", help="only create issues, don't touch the board")
    parser.add_argument("--file", default=str(HERE / "issues.json"))
    args = parser.parse_args()

    spec = json.loads(pathlib.Path(args.file).read_text())
    gh = Gh(args.dry_run)
    repo = args.repo or detect_repo(gh)
    owner = repo.split("/")[0]
    print(f"Repository: {repo}{'  (dry run)' if args.dry_run else ''}")

    print("\n== Labels")
    for name, color in spec["labels"].items():
        gh.run("label", "create", name, "--color", color, "--force", "--repo", repo)

    print("\n== Renaming duplicate issue titles")
    for number, title in spec["renames"].items():
        gh.run("issue", "edit", number, "--title", title, "--repo", repo)

    project = None
    if not args.no_project:
        project = Project(gh, owner, pick_project(gh, owner, args.project))

    issues = existing_issues(gh, repo)
    fake_number = 10000  # placeholder numbers in dry-run mode

    def ensure_issue(title: str, body: str, labels: list, status: str = "") -> dict:
        nonlocal fake_number
        priority = next((l for l in labels if l in ("P1", "P2", "P3")), "P2")
        column = status or ("Todo" if priority == "P1" else "Backlog")
        if title in issues:
            print(f"  exists  #{issues[title]['number']} {title}")
            if project and not gh.dry_run:  # e.g. created by an earlier, interrupted run
                project.add(issues[title]["html_url"], column, only_if_empty=True)
            return issues[title]
        cmd = ["api", f"repos/{repo}/issues", "-f", f"title={title}", "-f", f"body={body}"]
        for label in labels:
            cmd += ["-f", f"labels[]={label}"]
        created = gh.json(*cmd)
        if created is None:  # dry run
            fake_number += 1
            created = {"number": fake_number, "id": 0, "html_url": f"https://github.com/{repo}/issues/new"}
        else:
            print(f"  created #{created['number']} {title}")
        issues[title] = created
        if project:
            project.add(created["html_url"], column)
        return created

    for epic in spec["epics"]:
        print(f"\n== {epic['key']}. {epic['title']}")
        status = epic.get("status", "")  # optional column override for the epic and its children
        parent = ensure_issue(f"{epic['key']}. {epic['title']}", epic["body"], epic["labels"], status)
        for child in epic["children"]:
            body = child["body"] + f"\n\nPart of #{parent['number']}."
            sub = ensure_issue(child["title"], body, child["labels"], status)
            # Link as a sub-issue; GitHub returns an error if it's already linked, which is fine.
            gh.run("api", "-X", "POST", f"repos/{repo}/issues/{parent['number']}/sub_issues",
                   "-F", f"sub_issue_id={sub['id']}", check=False)

    print("\nDone." if not args.dry_run else "\nDry run complete; nothing was changed.")


if __name__ == "__main__":
    main()
