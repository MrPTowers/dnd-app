#!/usr/bin/env python3
"""Makes the help site (#228) from the pages the app shows: docs/help/*.md and the pictures in them, nothing else.

Usage: scripts/make_help_site.py <out dir> [version]

Plain HTML, needs only Python. Stops with a message at anything it can't show: a broken link, a missing picture.
.github/workflows/site.yml puts the result on GitHub Pages with each release.
"""
import html
import json
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HELP = ROOT / "docs/help"
PAGE_ASSETS = ROOT / "assets/player_page"
SECTIONS = ["Start here", "Play", "World", "Tools", "Players", "The app"]  # the order of core/help.cpp
REPO = "https://github.com/MrPTowers/dnd-app"
ABOUT = "Help for DnD Toolbox, an app for Dungeon Masters: prepare and run a campaign from your own notes."


def fail(message):
    sys.exit(f"make_help_site: {message}")


def anchor(heading):  # as GitHub and core/help.cpp make them
    return "".join("-" if c == " " else c for c in heading.lower() if c in " -_" or c.isalnum())


def is_item(text):
    return re.match(r"([-*]|\d+\.) ", text)


class Page:
    def __init__(self, path):
        self.id = path.stem
        head, body = re.fullmatch(r"---\n(.*?)\n---\n(.*)", path.read_text(encoding="utf-8"), re.S).groups()
        fields = dict((part.strip() for part in line.split(":", 1)) for line in head.splitlines())
        self.title, self.section, self.order = fields["title"], fields["section"], int(fields["order"])
        if self.section not in SECTIONS:
            fail(f"{path.name}: no section called {self.section}")
        self.lines = body.splitlines()
        self.anchors = set()
        self.parts = [{"a": "", "t": self.title, "x": ""}]  # for the search: each heading and the words under it


class Writer:
    """One page's Markdown as HTML."""

    def __init__(self, page, pages, pictures):
        self.page, self.pages, self.pictures = page, pages, pictures

    def address(self, to):
        if re.match(r"https?://", to):
            return to
        target, _, part = to.partition("#")
        target = Path(target).stem if target else self.page.id
        if target not in self.pages or (part and part not in self.pages[target].anchors):
            fail(f"{self.page.id}.md: broken link {to}")
        return f"{target}.html" + (f"#{part}" if part else "")

    def picture(self, alt, to):
        source = (HELP / to).resolve()
        if not source.is_file():
            fail(f"{self.page.id}.md: no picture {to}")
        self.pictures.add(source)
        with source.open("rb") as f:
            size = f.read(24)[16:]  # a PNG's width and height: the page keeps their place while they load
        width, height = int.from_bytes(size[:4], "big"), int.from_bytes(size[4:], "big")
        return (f'<a class="picture" href="pictures/{source.name}"><img src="pictures/{source.name}" '
                f'alt="{html.escape(alt)}" width="{width}" height="{height}" loading="lazy"></a>')

    def inline(self, text):
        codes = []

        def keep(match):
            codes.append(f"<code>{html.escape(match[1])}</code>")
            return f"\0{len(codes) - 1}\0"

        def link(match):
            address = self.address(html.unescape(match[2]))
            return f'<a href="{html.escape(address)}">{match[1]}</a>'

        text = html.escape(re.sub(r"`([^`]+)`", keep, text), quote=False)
        text = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", link, text)
        text = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", text)
        text = re.sub(r"\*([^*\s](?:[^*]*[^*\s])?)\*", r"<em>\1</em>", text)
        return re.sub("\0(\\d+)\0", lambda m: codes[int(m[1])], text)

    def tree(self, lines):
        out = []
        for line in lines:
            wide = re.fullmatch(r"\s*(.*?\S) {3,}(\S.*)", line)
            if wide:
                name, what = wide.groups()
            else:
                name, what = line.strip(), ""
            depth = (len(line) - len(line.lstrip())) // 2
            out.append(f'<div class="{"" if what else "alone"}"><span style="--in:{depth}">{html.escape(name)}</span>'
                       f"<span>{html.escape(what)}</span></div>")
        return f'<div class="tree">{"".join(out)}</div>'

    def keys(self, lines):
        rows = (re.split(r"\s{2,}", line.strip(), maxsplit=1) for line in lines if line.strip())
        return ('<div class="table"><table class="keys">' + "".join(
            f"<tr><td><kbd>{html.escape(keys)}</kbd></td><td>{html.escape(what)}</td></tr>" for keys, what in rows) +
            "</table></div><p>You can change most of them in the app, in <strong>Settings → Keyboard shortcuts</strong>.</p>")

    def table(self, lines):
        rows = [[cell.strip() for cell in line.strip().strip("|").split("|")] for line in lines]
        head = "".join(f"<th>{self.inline(c)}</th>" for c in rows[0])
        body = "".join("<tr>" + "".join(f"<td>{self.inline(c)}</td>" for c in row) + "</tr>" for row in rows[2:])
        return f'<div class="table"><table><thead><tr>{head}</tr></thead><tbody>{body}</tbody></table></div>'

    def items(self, lines):
        """A list, with the lists and paragraphs inside its items."""
        numbered = lines[0][0].isdigit()
        items = []
        for line in lines:
            mark = is_item(line)
            if mark:
                items.append([line[mark.end():]])
                width = mark.end()
            else:
                items[-1].append(line[min(width, len(line) - len(line.lstrip())):])
        tag = "ol" if numbered else "ul"
        inside = (self.blocks(item) for item in items)
        return f"<{tag}>" + "".join(
            "<li>" + re.sub(r"^<p>(.*?)</p>", r"\1", item, count=1, flags=re.S) + "</li>" for item in inside) + f"</{tag}>"

    def blocks(self, lines):
        out, i = [], 0
        while i < len(lines):
            line, start = lines[i], i
            if not line.strip():
                i += 1
            elif line.startswith("```"):
                i += 1
                while i < len(lines) and not lines[i].startswith("```"):
                    i += 1
                if i == len(lines):
                    fail(f"{self.page.id}.md: a ``` block without an end")
                code = lines[start + 1:i]
                i += 1
                kind = line[3:].strip()
                if kind == "tree":
                    out.append(self.tree(code))
                elif kind == "shortcuts":
                    out.append(self.keys(code))
                else:
                    out.append(f"<pre><code>{html.escape(chr(10).join(code))}</code></pre>")
            elif match := re.match(r"(#+) (.*)", line):
                level, text = min(len(match[1]), 4), match[2].strip()
                out.append(f'<h{level} id="{anchor(text)}">{self.inline(text)}'
                           f'<a class="here" href="#{anchor(text)}" aria-label="Link to this part">#</a></h{level}>')
                i += 1
            elif match := re.fullmatch(r"!\[([^\]]*)\]\(([^)]+)\)", line.strip()):
                out.append(self.picture(*match.groups()))
                i += 1
            elif line.startswith("|"):
                while i < len(lines) and lines[i].startswith("|"):
                    i += 1
                out.append(self.table(lines[start:i]))
            elif line.startswith(">"):
                while i < len(lines) and lines[i].startswith(">"):
                    i += 1
                out.append(f"<blockquote>{self.blocks([part[1:].lstrip() for part in lines[start:i]])}</blockquote>")
            elif is_item(line):
                number = line[0].isdigit()
                i += 1
                while i < len(lines):  # up to a line that isn't in the list; an empty one may be between items
                    ahead = next((n for n in range(i, len(lines)) if lines[n].strip()), len(lines))
                    if ahead == len(lines):
                        break
                    mark = is_item(lines[ahead])
                    if not (lines[ahead].startswith("  ") or (mark and lines[ahead][0].isdigit() == number)):
                        break
                    i = ahead + 1
                out.append(self.items(lines[start:i]))
            else:
                while i < len(lines) and lines[i].strip() and not re.match(r"```|#+ |\||>|!\[", lines[i]) and (
                        i == start or not is_item(lines[i])):
                    i += 1
                out.append(f"<p>{self.inline(' '.join(part.strip() for part in lines[start:i]))}</p>")
        return "".join(out)


def scan(page):
    """The page's headings, and its words for the search."""
    code = False
    for line in page.lines:
        if line.startswith("```"):
            code = not code
        elif not code and (match := re.match(r"#+ (.*)", line)):
            text = match[1].strip()
            page.anchors.add(anchor(text))
            page.parts.append({"a": anchor(text), "t": text, "x": ""})
        elif line.strip() and not re.fullmatch(r"[|\- ]+", line):
            words = re.sub(r"!\[[^\]]*\]\([^)]*\)", "", line)
            words = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", words)
            words = re.sub(r"^\s*([-*]|\d+\.) ", "", words)
            page.parts[-1]["x"] += " " + re.sub(r"[*`]", "", words).replace("|", " ")
    for part in page.parts:
        part["x"] = " ".join(part["x"].split())


def contents(pages, current):
    out = []
    for section in SECTIONS:
        links = "".join(
            f'<li><a href="{p.id}.html"{" aria-current=page" if p.id == current else ""}>{html.escape(p.title)}</a></li>'
            for p in pages if p.section == section)
        out.append(f"<h2>{section}</h2><ul>{links}</ul>")
    return "".join(out)


def document(title, body, pages, current, version):
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{html.escape(title)}</title>
<meta name="description" content="{html.escape(ABOUT)}">
<link rel="icon" href="icon.png"><link rel="stylesheet" href="fonts.css"><link rel="stylesheet" href="site.css">
</head><body>
<a class="skip" href="#text">Go to the text</a>
<header><a class="brand" href="index.html"><img src="icon.png" alt="" width="28" height="28">DnD Toolbox</a>
<button id="menu" aria-expanded="false" aria-controls="contents">Pages</button>
<div class="search"><input id="query" type="search" placeholder="Search the help" aria-label="Search the help"
autocomplete="off"><div id="hits" hidden></div></div></header>
<div class="columns"><nav id="contents" aria-label="Help pages">{contents(pages, current)}</nav>
<main id="text">{body}
<footer>For version {html.escape(version)}. <a href="{REPO}">DnD Toolbox on GitHub</a></footer></main></div>
<script src="search-words.js"></script><script src="site.js"></script>
</body></html>
"""


def start_page():
    return f"""<h1>DnD Toolbox help</h1>
<p>An app for Dungeon Masters: prepare and run a campaign from your own notes. These are the same pages as in the app,
where <kbd>F1</kbd> opens the one you need.</p>
<div class="cards">
<a href="getting-started.html"><b>I run the game</b><span>Set the app up and find your way in it.</span></a>
<a href="player-guide.html"><b>I'm a player</b><span>Your link, your sheet and rolling dice.</span></a>
<a href="{REPO}/releases/latest"><b>Get the app</b><span>The latest version, for Windows and Linux.</span></a>
</div>"""


CSS = """
:root { --bg:#101215; --surface:#191c21; --raised:#22262d; --text:#ebe8e1; --muted:#9aa0a8; --accent:#dcaa48;
  --line:#2b3038; --frame:#3b414b; --link:#68a0e2; color-scheme:dark; }
@media (prefers-color-scheme: light) { :root { --bg:#e4e7ec; --surface:#f2f4f7; --raised:#ffffff; --text:#1c2026;
  --muted:#5c646f; --accent:#7d570c; --line:#ced3db; --frame:#c3c9d2; --link:#2560a0; color-scheme:light; } }
* { box-sizing:border-box; }
html { scroll-padding-top:76px; }
body { margin:0; background:var(--bg); color:var(--text); font:16px/1.6 Inter, system-ui, sans-serif; overflow-wrap:break-word; }
a { color:var(--link); }
:focus-visible { outline:2px solid var(--accent); outline-offset:2px; }
.skip { position:absolute; left:-999px; } .skip:focus { left:8px; top:8px; z-index:9; background:var(--raised); padding:8px; }
header { position:sticky; top:0; z-index:5; display:flex; gap:16px; align-items:center; padding:10px 24px;
  background:var(--surface); border-bottom:1px solid var(--line); }
.brand { display:flex; gap:10px; align-items:center; font:1.15em Cinzel, Georgia, serif; color:var(--accent);
  text-decoration:none; white-space:nowrap; } .brand img { border-radius:6px; }
.search { position:relative; flex:1 1 auto; max-width:26em; margin-left:auto; min-width:0; }
input, #menu { font:inherit; color:var(--text); background:var(--raised); border:1px solid var(--frame); border-radius:8px;
  padding:6px 12px; }
input { width:100%; }
#menu { display:none; cursor:pointer; }
#hits { position:absolute; right:0; top:calc(100% + 6px); width:max(100%, min(30em, 92vw)); max-height:70vh; overflow-y:auto;
  background:var(--raised); border:1px solid var(--frame); border-radius:8px; padding:6px; box-shadow:0 8px 24px rgba(0,0,0,.35); }
#hits a { display:block; padding:8px 10px; border-radius:6px; text-decoration:none; color:var(--text); }
#hits a:hover, #hits a.on { background:var(--bg); }
#hits span { display:block; color:var(--muted); font-size:.85em; } #hits p { margin:8px 10px; color:var(--muted); }
.columns { display:grid; grid-template-columns:15em minmax(0, 1fr); max-width:76em; margin:0 auto; }
nav { padding:20px 12px 40px 24px; border-right:1px solid var(--line); }
@media (min-width:821px) { nav { position:sticky; top:60px; height:calc(100vh - 60px); overflow-y:auto; } }
nav h2 { font-size:.75em; letter-spacing:.1em; text-transform:uppercase; color:var(--muted); margin:18px 0 4px 10px; }
nav h2:first-child { margin-top:0; }
nav ul { list-style:none; margin:0; padding:0; }
nav a { display:block; padding:4px 10px; border-radius:6px; color:var(--text); text-decoration:none; }
nav a:hover { background:var(--surface); }
nav a[aria-current] { background:var(--raised); color:var(--accent); box-shadow:inset 2px 0 var(--accent); }
main { padding:28px 40px 60px; max-width:54em; min-width:0; }
h1, main h2, h3 { font-family:Cinzel, Georgia, serif; font-weight:400; line-height:1.25; }
h1 { color:var(--accent); font-size:2em; margin:0 0 .5em; }
main h2 { font-size:1.4em; margin:1.8em 0 .5em; padding-bottom:.25em; border-bottom:1px solid var(--line); }
h3 { font-size:1.15em; margin:1.5em 0 .4em; }
.here { margin-left:.4em; color:var(--muted); text-decoration:none; opacity:0; } :is(h2, h3):hover .here, .here:focus { opacity:1; }
main li { margin:.35em 0; } main ul, main ol { padding-left:1.4em; }
code, kbd { font:.88em ui-monospace, Consolas, Menlo, monospace; background:var(--raised); border:1px solid var(--line);
  border-radius:4px; padding:.1em .35em; }
kbd { white-space:nowrap; }
pre { background:var(--surface); border:1px solid var(--line); border-radius:8px; padding:12px 16px; white-space:pre-wrap; }
pre code { background:none; border:none; padding:0; }
blockquote { margin:1em 0; padding:.1em 1em; border-left:3px solid var(--accent); background:var(--surface); }
.table { overflow-x:auto; margin:1em 0; }
table { border-collapse:collapse; width:100%; }
th, td { text-align:left; vertical-align:top; padding:8px 12px; border-bottom:1px solid var(--line); }
th { color:var(--muted); font-size:.85em; } .keys td:first-child { width:1%; }
.tree { background:var(--surface); border:1px solid var(--line); border-radius:8px; padding:12px 16px; margin:1em 0; font-size:.92em; }
.tree div { display:grid; grid-template-columns:1fr 1fr; gap:16px; } .tree .alone { grid-template-columns:1fr 0; }
.tree span:first-child { padding-left:calc(var(--in) * 1.1em); } .tree span:last-child { color:var(--muted); }
.picture { display:block; margin:1.4em 0; }
.picture img { display:block; max-width:100%; width:auto; height:auto; max-height:70vh; border:1px solid var(--frame); border-radius:8px; }
.cards { display:grid; grid-template-columns:repeat(auto-fit, minmax(13em, 1fr)); gap:14px; margin:1.6em 0; }
.cards a { padding:16px 18px; background:var(--surface); border:1px solid var(--frame); border-radius:8px; color:var(--text);
  text-decoration:none; }
.cards a:hover { border-color:var(--accent); } .cards b { display:block; color:var(--accent); } .cards span { color:var(--muted); }
.next { display:flex; flex-wrap:wrap; justify-content:space-between; gap:12px; margin-top:3em; } .next a:last-child { margin-left:auto; }
footer { margin-top:3em; padding-top:1em; border-top:1px solid var(--line); color:var(--muted); font-size:.85em; }
@media (max-width:820px) {
  header { gap:10px; padding:10px 14px; } #menu { display:block; } .columns { display:block; } main { padding:22px 18px 50px; }
  nav { display:none; border:none; border-bottom:1px solid var(--line); padding:14px; } nav.open { display:block; }
  nav a { padding:8px 10px; }
}
@media (max-width:480px) { .brand { font-size:0; gap:0; } }
@media print { header, nav, .next { display:none; } .columns { display:block; } }
"""

JS = """'use strict';
// The page list on a narrow screen, and the search. Works the way the app's does: every word has to be there, titles first.
const nav = document.getElementById('contents'), menu = document.getElementById('menu');
menu.addEventListener('click', () => menu.setAttribute('aria-expanded', nav.classList.toggle('open')));
const here = nav.querySelector('[aria-current]');
if (here) nav.scrollTop = here.offsetTop - nav.clientHeight / 2;

const query = document.getElementById('query'), hits = document.getElementById('hits');
let at = -1;
function around(text, word) {
  let from = Math.max(0, text.toLowerCase().indexOf(word) - 30);
  if (from) from = text.indexOf(' ', from) + 1;
  const cut = text.slice(from, from + 120);
  return cut.length < 120 ? cut : cut.slice(0, cut.lastIndexOf(' ')) + '...';
}
function search() {
  const words = query.value.toLowerCase().split(/\\s+/).filter(Boolean);
  const all = text => words.every(w => text.toLowerCase().includes(w));
  const titles = [], texts = [];
  for (const page of words.length ? HELP : [])
    for (const part of page.parts) {
      const hit = { to: page.id + '.html' + (part.a && '#' + part.a), title: part.a ? page.title + ': ' + part.t : part.t };
      if (all(part.t)) titles.push(hit);
      else if (all(part.t + ' ' + part.x)) texts.push({ ...hit, text: around(part.x, words[0]) });
    }
  hits.replaceChildren(...titles.concat(texts).slice(0, 12).map(hit => {
    const a = document.createElement('a');
    a.href = hit.to;
    a.textContent = hit.title;
    if (hit.text) a.appendChild(document.createElement('span')).textContent = hit.text;
    return a;
  }));
  if (!hits.children.length) hits.appendChild(document.createElement('p')).textContent = 'Nothing in the help has all of these words.';
  hits.hidden = !words.length;
  mark(titles.length + texts.length ? 0 : -1);
}
function mark(i) {
  const links = hits.querySelectorAll('a');
  at = links.length ? (i + links.length) % links.length : -1;
  links.forEach((a, n) => a.classList.toggle('on', n === at));
  if (at >= 0) links[at].scrollIntoView({ block: 'nearest' });
}
query.addEventListener('input', search);
query.addEventListener('focus', search);
query.addEventListener('keydown', e => {
  if (e.key === 'ArrowDown' || e.key === 'ArrowUp') { e.preventDefault(); mark(at + (e.key === 'ArrowDown' ? 1 : -1)); }
  else if (e.key === 'Enter' && at >= 0) { hits.querySelectorAll('a')[at].click(); hits.hidden = true; }
  else if (e.key === 'Escape') hits.hidden = true;
});
document.addEventListener('pointerdown', e => { if (!e.target.closest('.search')) hits.hidden = true; });
document.addEventListener('keydown', e => {
  if (e.key === '/' && !e.ctrlKey && !e.metaKey && document.activeElement !== query) { e.preventDefault(); query.focus(); }
});
"""


def main():
    if len(sys.argv) not in (2, 3):
        fail("say where it goes: scripts/make_help_site.py <out dir> [version]")
    out = Path(sys.argv[1])
    version = sys.argv[2] if len(sys.argv) == 3 else re.search(
        r"VERSION (\d+\.\d+\.\d+)", (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"))[1]
    pages = sorted((Page(path) for path in HELP.glob("*.md")), key=lambda p: (SECTIONS.index(p.section), p.order))
    by_id = {page.id: page for page in pages}
    for page in pages:
        scan(page)

    (out / "pictures").mkdir(parents=True, exist_ok=True)
    pictures = set()
    for i, page in enumerate(pages):
        body = f"<h1>{html.escape(page.title)}</h1>" + Writer(page, by_id, pictures).blocks(page.lines)
        around = ""
        if i > 0:
            around += f'<a href="{pages[i - 1].id}.html">&larr; {html.escape(pages[i - 1].title)}</a>'
        if i + 1 < len(pages):
            around += f'<a href="{pages[i + 1].id}.html">{html.escape(pages[i + 1].title)} &rarr;</a>'
        body += f'<div class="next">{around}</div>'
        (out / f"{page.id}.html").write_text(
            document(f"{page.title} - DnD Toolbox", body, pages, page.id, version), encoding="utf-8")
    start = document("DnD Toolbox help", start_page(), pages, "", version)
    (out / "index.html").write_text(start, encoding="utf-8")
    # A page that isn't there: whole addresses, since it can be asked for from any folder.
    lost = document("Not found - DnD Toolbox", "<h1>That page isn't here</h1><p>It may have moved. Look for it in the "
                    "list or search for it.</p>", pages, "", version)
    (out / "404.html").write_text(lost.replace("<head>", '<head><base href="/dnd-app/">'), encoding="utf-8")
    for picture in pictures:
        shutil.copyfile(picture, out / "pictures" / picture.name)
    for name in ("fonts.css", "icon.png"):
        shutil.copyfile(PAGE_ASSETS / name, out / name)
    (out / "site.css").write_text(CSS.lstrip(), encoding="utf-8")
    (out / "site.js").write_text(JS, encoding="utf-8")
    words = json.dumps([{"id": p.id, "title": p.title, "parts": p.parts} for p in pages], ensure_ascii=False)
    (out / "search-words.js").write_text(f"const HELP = {words};\n", encoding="utf-8")
    print(f"{len(pages)} pages in {out}")


if __name__ == "__main__":
    main()
