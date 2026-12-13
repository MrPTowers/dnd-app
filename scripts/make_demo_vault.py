#!/usr/bin/env python3
"""A small made-up vault for the docs' screenshots (#464).

Everything in it is invented: a world called the Brine Reaches, one campaign ("The Drowned Bell"), a party of four,
NPCs, places, sessions, scenes, quests, a Music note, a few silent sound files and a saved encounter. It never
copies anything from a real vault.

Usage: scripts/make_demo_vault.py <out folder>
Then:  ./build/DND-App --vault <out folder> --campaign "Brine Reaches/Campaigns/The Drowned Bell" --page home ...
       (--seed-config <out folder>/.seed adds a fight in the Encounter tracker)
"""
import json
import os
import shutil
import struct
import sys

out = sys.argv[1]
if os.path.exists(out):
    shutil.rmtree(out)
WORLD = 'Brine Reaches'
CAMPAIGN = f'{WORLD}/Campaigns/The Drowned Bell'


def write(rel, text):
    path = os.path.join(out, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8') as f:
        f.write(text.lstrip('\n'))


def note(rel, tags, body, props=''):
    tag_lines = ''.join(f'  - {t}\n' for t in tags)
    write(rel, f'---\n{props}tags:\n{tag_lines}---\n{body.strip()}\n')


def silent_wav(rel, seconds=1.0):
    path = os.path.join(out, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    frames = int(48000 * seconds)
    data = b'\0' * (frames * 4)
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVEfmt ' +
                struct.pack('<IHHIIHH', 16, 1, 2, 48000, 192000, 4, 16) + b'data' + struct.pack('<I', len(data)) + data)


write('.obsidian/app.json', '{}\n')

# ---- The world ---------------------------------------------------------------------------------------------------
npcs = {
    'Captain Ysolde Marr': ('Port Saltmere', 'Captain of the *Gull\'s Due*, owes the Tidewardens more than money.',
                            'The Tidewardens'),
    'Brother Tamsin': ('The Drowned Abbey', 'Last monk of the abbey; rings a bell no one else can hear.', ''),
    'Old Gav': ('Port Saltmere', 'Ferryman. Knows every reef by its sound.', ''),
    'Harbormaster Quell': ('Port Saltmere', 'Counts every crate twice. Takes bribes once.', 'The Tidewardens'),
    'Nerissa Vane': ('Gullrock Lighthouse', 'Keeper of the light, collector of drowned letters.', ''),
}
for name, (home, text, group) in npcs.items():
    links = f'\n- Lives in [[{home}]]' + (f'\n- Member of [[{group}]]' if group else '')
    note(f'{WORLD}/Characters/NPCs/{name}.md', ['npc'], f'# {name}\n\n{text}\n\n## Relationships{links}\n')

note(f'{WORLD}/Places/Port Saltmere.md', ['settlement'],
     '# Port Saltmere\n\nA town of tar and gulls on the Brine Reaches. Population 4,200.\n\n'
     '- Harbor run by [[Harbormaster Quell]]\n- Ferry: [[Old Gav]]\n', 'type: town\npopulation: 4200\n')
note(f'{WORLD}/Places/The Drowned Abbey.md', ['place'],
     '# The Drowned Abbey\n\nHalf under the tide since the Long Storm. Its bell still rings at low water.\n'
     '\n- Kept by [[Brother Tamsin]]\n')
note(f'{WORLD}/Places/Gullrock Lighthouse.md', ['place'],
     '# Gullrock Lighthouse\n\nThe last light before open sea. [[Nerissa Vane]] keeps it.\n')
note(f'{WORLD}/Groups/The Tidewardens.md', ['group'],
     '# The Tidewardens\n\nSmugglers who call themselves a guild. Their mark is a knotted rope.\n')

# ---- The campaign ------------------------------------------------------------------------------------------------
write(f'{CAMPAIGN}/DnD Toolbox/Campaign.md',
      '---\ndnd-toolbox: campaign\ndnd-toolbox-version: 1\ngame-date: "1042-04-12 19:30"\n'
      'session-pins: "note:Brine Reaches/Characters/NPCs/Captain Ysolde Marr.md"\n---\n# The Drowned Bell\n')

party = [
    ('Wren Ashdown', 'Alex', 'Rogue', 'Thief', 24, 'Halfling', {'str': 8, 'dex': 18, 'con': 14, 'int': 12, 'wis': 13, 'cha': 14},
     15, 38, ['dex', 'int'], {'Stealth': 2, 'Sleight of Hand': 2, 'Perception': 1, 'Acrobatics': 1},
     [('Shortsword', '+7', '1d6+4 piercing', '5 ft.', 'Finesse, Light'), ('Hand Crossbow', '+7', '1d6+4 piercing',
                                                                             '30/120 ft.', 'Light, Loading')], []),
    ('Brannoc Vell', 'Sam', 'Paladin', 'Oath of the Ancients', 49, 'Dwarf',
     {'str': 17, 'dex': 10, 'con': 16, 'int': 8, 'wis': 12, 'cha': 15}, 18, 49, ['wis', 'cha'],
     {'Athletics': 1, 'Insight': 1, 'Persuasion': 1},
     [('Longsword', '+6', '1d8+3 slashing', '5 ft.', 'Versatile')],
     [('Bless', 1), ('Cure Wounds', 1), ('Ensnaring Strike', 1), ('Misty Step', 2)]),
    ('Sefi Moonwater', 'Jo', 'Druid', 'Circle of the Sea', 38, 'Sea Elf',
     {'str': 10, 'dex': 14, 'con': 14, 'int': 12, 'wis': 18, 'cha': 10}, 14, 38, ['int', 'wis'],
     {'Nature': 1, 'Survival': 1, 'Animal Handling': 1},
     [('Quarterstaff', '+2', '1d6 bludgeoning', '5 ft.', 'Versatile')],
     [('Shillelagh', 0), ('Thunderwave', 1), ('Healing Word', 1), ('Moonbeam', 2), ('Call Lightning', 3)]),
    ('Ilyas Corrin', 'Max', 'Wizard', 'School of Divination', 20, 'Human',
     {'str': 8, 'dex': 14, 'con': 13, 'int': 18, 'wis': 12, 'cha': 10}, 12, 32, ['int', 'wis'],
     {'Arcana': 1, 'History': 1, 'Investigation': 1},
     [('Dagger', '+5', '1d4+2 piercing', '20/60 ft.', 'Finesse, Thrown')],
     [('Fire Bolt', 0), ('Shield', 1), ('Magic Missile', 1), ('Detect Magic', 1), ('Misty Step', 2), ('Fireball', 3)]),
]
hit_dice = {'Rogue': 8, 'Paladin': 10, 'Druid': 8, 'Wizard': 6}
slots = {'Rogue': [0] * 9, 'Paladin': [3, 0, 0, 0, 0, 0, 0, 0, 0], 'Druid': [4, 3, 3, 0, 0, 0, 0, 0, 0],
         'Wizard': [4, 3, 3, 0, 0, 0, 0, 0, 0]}
levels = {'Rogue': 5, 'Paladin': 5, 'Druid': 5, 'Wizard': 5}
for (name, player, cls, sub, hp_now, species, abilities, ac, max_hp, saves, skills, attacks, spells) in party:
    character = {
        'format': 'dnd-toolbox-character', 'version': 1, 'name': name, 'player': player, 'species': species,
        'background': 'Sailor', 'alignment': 'Neutral Good', 'edition': 2014, 'experience': 6500,
        'classes': [{'name': cls, 'subclass': sub, 'level': levels[cls], 'hitDie': hit_dice[cls], 'hitDiceUsed': 0}],
        'abilities': abilities, 'armorClass': ac, 'hp': min(hp_now, max_hp), 'maxHp': max_hp, 'tempHp': 0,
        'initiative': (abilities['dex'] - 10) // 2, 'speed': 25 if species in ('Halfling', 'Dwarf') else 30,
        'passivePerception': 10 + (abilities['wis'] - 10) // 2 + (3 if 'Perception' in skills else 0),
        'saveProficiencies': saves, 'skills': skills, 'languages': ['Common', 'Aquan'] if 'Sea' in species else ['Common'],
        'senses': ['Darkvision 60 ft.'] if species in ('Dwarf', 'Sea Elf') else [],
        'attacks': [{'name': a[0], 'toHit': a[1], 'damage': a[2], 'range': a[3], 'notes': a[4]} for a in attacks],
        'spells': [{'name': s, 'level': lv, 'prepared': True, 'alwaysPrepared': False, 'source': cls, 'notes': ''}
                   for s, lv in spells],
        'spellcastingAbility': {'Paladin': 'cha', 'Druid': 'wis', 'Wizard': 'int'}.get(cls, ''),
        'spellSlots': slots[cls], 'spellSlotsUsed': [1, 0, 0, 0, 0, 0, 0, 0, 0] if spells else [0] * 9,
        'pactMagic': {'slots': 0, 'level': 0, 'used': 0},
        'items': [{'name': 'Potion of Healing', 'quantity': 2, 'weight': 0.5, 'equipped': False, 'attuned': False,
                   'notes': '', 'spent': 0, 'needsAttunement': False, 'type': 'Potion', 'rarity': 'Common',
                   'description': 'You regain 2d4 + 2 hit points when you drink this potion.', 'tags': ''},
                  {'name': 'Rope, hempen (50 feet)', 'quantity': 1, 'weight': 10.0, 'equipped': False,
                   'attuned': False, 'notes': 'Knotted, Tidewarden style', 'spent': 0, 'needsAttunement': False,
                   'type': 'Adventuring gear', 'rarity': '', 'description': '', 'tags': ''}],
        'features': [], 'resources': [], 'coins': {'cp': 12, 'sp': 30, 'ep': 0, 'gp': 85, 'pp': 1},
        'conditions': [], 'deathSaves': {'successes': 0, 'failures': 0}, 'inspiration': name == 'Sefi Moonwater',
        'armorProficiencies': [], 'weaponProficiencies': [], 'toolProficiencies': [], 'jackOfAllTrades': False,
        'notes': '', 'pcNote': f'{CAMPAIGN}/PCs/{name}.md', 'portrait': '', 'ddbId': '', 'spellList': '',
    }
    write(f'{CAMPAIGN}/DnD Toolbox/Characters/{name}.json', json.dumps(character, indent=2) + '\n')
    note(f'{CAMPAIGN}/PCs/{name}.md', ['pc'], f'# {name}\n\nPlayed by {player}. {species} {cls.lower()}.\n')

sessions = [
    ('1042-04-01', 1, 'The party signs on with [[Captain Ysolde Marr]] in [[Port Saltmere]]. A crate of bells, no '
                      'manifest.'),
    ('1042-04-05', 2, 'Fog off [[Gullrock Lighthouse]]. [[Nerissa Vane]] hands Wren a drowned letter addressed to '
                      'nobody. The bell rings from under the water.'),
]
for i, (date, number, text) in enumerate(sessions):
    prev = f'[[{sessions[i - 1][0]}]]' if i else 'N/A'
    nxt = f'[[{sessions[i + 1][0]}]]' if i + 1 < len(sessions) else 'N/A'
    note(f'{CAMPAIGN}/Sessions/{date}.md', ['dnd/session'],
         f'> [!abstract] Navigation\n> **Previous:** {prev}\n> **Next:** {nxt}\n\n## Live Notes\n\n{text}\n',
         f'date: {date}\ngroup: DB\nsession: {number}\n')

write(f'{CAMPAIGN}/Session Prep.md', f'''
---
tags:
  - utility
---
# Session 3

The bell's crate is gone. [[Harbormaster Quell]] says it never landed.

- [ ] Let Wren read the drowned letter again
- [ ] Foreshadow the abbey's low tide

## Scene: The harbor at night
Music: Foreboding
Ambience: Stormy harbor
Rain on the docks. [[Old Gav]] waits at the ferry with a lantern.

## Scene: Smugglers in the warehouse
Encounter: Warehouse smugglers
Music: Battle
Ambience: Busy tavern
Tidewardens unloading the bell crate. [[Captain Ysolde Marr]] is with them.

## Scene: Low tide at the abbey
Music: Wondrous
[[Brother Tamsin]] rings the bell for the first time in forty years.
''')
write(f'{CAMPAIGN}/Future Plans.md', '# Future plans\n\n- The bell wakes something in the deep.\n')
write(f'{CAMPAIGN}/Quests.md', '''
# Quests

## The bell crate
Status: active
Players: yes
Find the crate that went missing from the *Gull's Due*. [[Captain Ysolde Marr]] pays 200 gp.

## A letter for nobody
Status: open
Players: yes
[[Nerissa Vane]] wants to know who wrote the drowned letter.

## Factions
- [[The Tidewardens]]: -1 (Wary)
''')
write(f'{CAMPAIGN}/DnD Toolbox/Encounters/Warehouse smugglers.md', '''
---
tags:
  - dnd-toolbox/encounter
status: planned
round: 0
turn: 0
---
# Warehouse smugglers

| Name | Type | Init mod | Initiative | HP | Max HP | AC | Conditions | XP | Monster |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Bandit Captain | NPC | +3 | 0 | 65 | 65 | 15 |  | 450 | Bandit Captain |
| Bandit 1 | NPC | +1 | 0 | 11 | 11 | 12 |  | 25 | Bandit |
| Bandit 2 | NPC | +1 | 0 | 11 | 11 | 12 |  | 25 | Bandit |
| Thug | NPC | +0 | 0 | 32 | 32 | 11 |  | 100 | Thug |
''')

# ---- Music and ambience ------------------------------------------------------------------------------------------
moods = {
    'Ambient': {'Harbor': ['Gulls at Dawn', 'Tar and Rope', 'Lantern Row'],
                'Foreboding': ['Under the Tide', 'Fog Bell', 'The Drowned Choir'],
                'Wondrous': ['Low Water Light', 'Sea Glass']},
    'Battle': {'Fast': ['Boarding Party', 'Cutlass Dance', 'Storm Rigging'],
               'Boss': ['The Deep Wakes', 'Captain of Nothing']},
    'Tavern': {'Tavern': ['The Salty Gull', 'Three Pints Down', 'Shanty for a Ghost']},
}
music = '---\ntags:\n  - utility\n---\nSong choices\n\n'
for group, inner in moods.items():
    music += f'# {group}\n\n'
    for mood, tracks in inner.items():
        music += f'###### {mood}\n\n'
        for i, t in enumerate(tracks, 1):
            slug = t.lower().replace(' ', '-')
            music += f'{i}. {t}: an original demo track\n    - https://example.com/music/{slug}\n'
        music += '\n'
write(f'{WORLD}/Music.md', music)
for rel in ['Weather/rain', 'Weather/wind', 'Sea/waves', 'Sea/gulls', 'Tavern/crowd', 'Tavern/fireplace',
            'Dungeon/drips', 'Stingers/thunder', 'Stingers/door slam', 'Stingers/bell toll']:
    silent_wav(f'Audio/{rel}.wav')
write(f'{WORLD}/Ambience Presets.md', '''
---
tags:
  - utility
---
Ambience presets for the Music tab.

# Stormy harbor
- Weather/rain: 60%
- Sea/waves: 40%
- Weather/wind: 25%

# Busy tavern
- Tavern/crowd: 70%
- Tavern/fireplace: 40%
''')

# ---- A fight for the Encounter screenshots (--seed-config <out>/.seed) --------------------------------------------
combatants = [
    ('Wren Ashdown', True, 21, 4, 15, 24, 38), ('Bandit Captain', False, 17, 3, 15, 41, 65),
    ('Brannoc Vell', True, 14, 0, 18, 49, 49), ('Bandit 1', False, 12, 1, 12, 4, 11),
    ('Sefi Moonwater', True, 11, 2, 14, 38, 38), ('Thug', False, 9, 0, 11, 32, 32),
    ('Ilyas Corrin', True, 7, 2, 12, 20, 32),
]
xp = {'Bandit Captain': 450, 'Bandit 1': 25, 'Thug': 100}
session = {'encounter': {'active': 1, 'round': 2, 'combatants': [
    {'id': i + 1, 'name': n, 'isPlayer': pc, 'initiative': ini, 'initiativeModifier': mod, 'armorClass': ac, 'hp': hp,
     'maxHp': mx, 'conditions': 0, 'monster': '' if pc else n.rstrip(' 1'), 'xp': xp.get(n, 0)}
    for i, (n, pc, ini, mod, ac, hp, mx) in enumerate(combatants)]}, 'history': []}
os.makedirs(os.path.join(out, '.seed'), exist_ok=True)
with open(os.path.join(out, '.seed', 'session.json'), 'w') as f:
    json.dump(session, f, indent=2)
print(f'Demo vault in {out}; campaign "{CAMPAIGN}"')
