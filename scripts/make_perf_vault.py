#!/usr/bin/env python3
"""A synthetic big vault for performance checks (#463).

Copies a small test vault (its campaign, characters and settings) and adds a world of linked notes shaped like the
real vault's templates: NPCs, settlements, nations, groups, sessions and lore notes, each with [[links]] to others.

Usage: scripts/make_perf_vault.py <test vault> <out folder> [notes, default 5000]
Then: ./build/DND-App --vault <out folder> --campaign "Campaigns/Test Run" ... (DND_PERF=1 reports slow frames).
"""
import os
import random
import shutil
import sys

src, out = sys.argv[1], sys.argv[2]
total = int(sys.argv[3]) if len(sys.argv) > 3 else 5000
rng = random.Random(463)

if os.path.exists(out):
    shutil.rmtree(out)
shutil.copytree(src, out)
os.makedirs(os.path.join(out, '.obsidian'), exist_ok=True)

syll = ['ka', 'ren', 'thal', 'mor', 'vi', 'dra', 'el', 'sha', 'gor', 'lin', 'bar', 'quo', 'zan', 'fey', 'tor', 'ash']
used = set()


def name(parts=2):
    while True:
        n = ''.join(rng.choice(syll) for _ in range(parts)).capitalize()
        n += ' ' + ''.join(rng.choice(syll) for _ in range(rng.randint(2, 3))).capitalize()
        if n not in used:
            used.add(n)
            return n


counts = {'npc': int(total * 0.6), 'settlement': int(total * 0.1), 'group': int(total * 0.06),
          'session': int(total * 0.04), 'nation': 24}
counts['lore'] = total - sum(counts.values())
nations = [name() for _ in range(counts['nation'])]
settlements = [(name(), rng.choice(nations)) for _ in range(counts['settlement'])]
groups = [name() for _ in range(counts['group'])]
npcs = [(name(), rng.choice(settlements)) for _ in range(counts['npc'])]
lore = [name() for _ in range(counts['lore'])]
everything = nations + [s for s, _ in settlements] + groups + [n for n, _ in npcs] + lore
words = ('the old road winds past the ruined tower where the river meets the sea and merchants trade silver for '
         'salt while the guard watches the gate and rumors spread of dragons beyond the mountains').split()


def prose(n):
    return ' '.join(rng.choice(words) for _ in range(n)).capitalize() + '.'


def links(k):
    return ', '.join('[[' + rng.choice(everything) + ']]' for _ in range(k))


def write(rel, text):
    path = os.path.join(out, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8') as f:
        f.write(text)


W = 'Sagar'
for n in nations:
    write(f'{W}/World Lore/Places/{n}/{n}.md',
          f'---\ntags:\n  - nation\n---\n# {n}\n\n## Description\n\n{prose(80)}\n\n## Cities\n\n' +
          ''.join(f'- [[{s}]]: {prose(8)}\n' for s, nat in settlements if nat == n) + f'\n## History\n\n{prose(120)}\n')
for s, nat in settlements:
    people = [p for p, (ss, _) in npcs if ss == s][:12]
    write(f'{W}/World Lore/Places/{nat}/{s}.md',
          f'---\ntags:\n  - settlement\ntype: city\nnation: "[[{nat}]]"\nregion:\npopulation: {rng.randint(200, 90000)}\n---\n'
          f'# {s}\n\n## Description\n\n{prose(60)}\n\n## Places\n\n{prose(30)} {links(3)}\n\n## People\n\n' +
          ''.join(f'- [[{p}]]\n' for p in people) + f'\n## History\n\n{prose(80)}\n')
for g in groups:
    members = rng.sample(npcs, 8)
    write(f'{W}/World Lore/Groups/{g}.md',
          f'---\ntags:\n  - group\n---\n# {g}\n\n## Members\n- Leaders\n\t- [[{members[0][0]}]]\n- Members\n' +
          ''.join(f'\t- [[{m}]]\n' for m, _ in members[1:]) + f'\n# History\n\n{prose(90)}\n\n# Description\n\n{prose(60)}\n')
for i, (p, (s, nat)) in enumerate(npcs):
    region = nations.index(nat) % 6
    faction = rng.choice(groups)
    write(f'{W}/Characters/NPCs/Region {region}/{p}.md',
          f'---\ntags:\n  - npc\nrace: {rng.choice(["human", "elf", "dwarf", "halfling", "tiefling", "orc"])}\n'
          f'age: {rng.randint(16, 300)}\ngender: {rng.choice(["male", "female", "nonbinary"])}\nlocation: "[[{s}]]"\n'
          f'faction: "[[{faction}]]"\nstatus: {rng.choice(["alive"] * 8 + ["dead", "missing"])}\ncampaign:\nfirst-seen:\n'
          f'last-seen:\ndnd-toolbox-template: 1\n---\n# {p}\n\n> [!summary] Quick reference\n> **Voice:** {prose(4)}\n'
          f'> **Mannerism:** {prose(5)}\n> **Wants:** {prose(5)}\n\n## Character Info\n\nDescription: {prose(50)}\n\n'
          f'#### Affiliations\n\n1. [[{faction}]]\n\n#### Likes: \n- {prose(3)}\n\n#### Dislikes:\n- {prose(3)}\n\n'
          f'#### Goals:\n{prose(20)}\n\n## Relationships\n\n{links(4)}\n')
for i in range(counts['session']):
    camp = 'Campaigns/Test Run/Sessions' if i % 2 == 0 else f'{W}/Campaigns/Old Campaign/Sessions'
    write(f'{camp}/Session {i // 2 + 1:03d}.md',
          f'---\ndate: 2025-{(i % 12) + 1:02d}-{(i % 27) + 1:02d}\ngroup:\nsession: {i // 2 + 1}\n'
          f'tags:\n  - dnd/session\n---\n\n## Live Notes\n\n' + ''.join(f'- {prose(15)} {links(2)}\n' for _ in range(25)))
for l in lore:
    write(f'{W}/World Lore/Notes/{l[0]}/{l}.md',
          f'---\ntags:\n  - lore\n---\n# {l}\n\n{prose(150)}\n\nSee {links(5)}.\n\n## More\n\n{prose(200)}\n')
print(f'{sum(1 for _, _, fs in os.walk(out) for f in fs if f.endswith(".md"))} notes in {out}')
