// Tests for the cloud Worker (assets/cloud/worker.mjs), run with Node 18+: node tests/cloud/worker_test.mjs
import assert from 'node:assert/strict';

// Small stand-ins for the Fetch API classes (some Node builds ship a broken one).
class Headers {
  constructor(init = {}) { this.map = new Map(Object.entries(init).map(([k, v]) => [k.toLowerCase(), v])); }
  get(k) { return this.map.has(k.toLowerCase()) ? this.map.get(k.toLowerCase()) : null; }
}
globalThis.Request = class {
  constructor(url, init = {}) {
    this.url = url; this.method = init.method || 'GET'; this.headers = new Headers(init.headers); this.body = init.body || '';
  }
  async json() { return JSON.parse(this.body); }
  async text() { return this.body; }
};
globalThis.Response = class {
  constructor(body, init = {}) { this.body = body; this.status = init.status || 200; this.headers = new Headers(init.headers); }
  async text() { return this.body; }
  async json() { return JSON.parse(this.body); }
};

const { default: worker, Party, applyAction, applyShared, roll, rollError, taleSpireRoll, publicSheet, editSheet } =
  await import('../../assets/cloud/worker.mjs');

class Storage {
  constructor() { this.map = new Map(); }
  async get(k) { return this.map.has(k) ? structuredClone(this.map.get(k)) : undefined; }
  async put(k, v) { this.map.set(k, structuredClone(v)); }
  async delete(k) { return this.map.delete(k); }
}

const env = { SYNC_KEY: 'key123' };
const objects = new Map();
env.PARTY = {
  idFromName: name => name,
  get: id => {
    if (!objects.has(id)) objects.set(id, new Party({ storage: new Storage() }, env));
    return objects.get(id);
  },
};
const base = 'https://dnd.example.workers.dev/p/campaign1234';
const call = (path, init) => worker.fetch(new Request(base + path, init), env);
const post = (path, body, key) => call(path, {
  method: 'POST', body: JSON.stringify(body), headers: key ? { 'X-Sync-Key': key } : {},
});

function sheet(name) {
  return {
    character: {
      name, hp: 20, maxHp: 24, tempHp: 0, inspiration: false, deathSaveSuccesses: 0, deathSaveFailures: 0,
      conditions: [], slotsMax: [2, 0, 0, 0, 0, 0, 0, 0, 0], slotsUsed: [0, 0, 0, 0, 0, 0, 0, 0, 0],
      pactSlots: 0, pactLevel: 0, pactUsed: 0, resources: [{ name: 'Rage', max: 2, used: 1, shortRest: false }],
      classes: [{ name: 'Fighter', level: 4, hitDie: 10, hitDiceUsed: 3 }], coins: [0, 0, 0, 12, 0],
      notes: 'secret plan', items: [{ name: 'Rope', quantity: 1, weight: 10, equipped: false, attuned: false }],
      customRolls: [], spells: [{ name: 'Shield', level: 1 }],
    },
    spellText: {}, rolls: [],
  };
}

const tests = [];
const test = (name, fn) => tests.push([name, fn]);

test('character builder drafts and submit', () => {
  const c = sheet('A').character;
  assert.ok(!applyAction(c, { op: 'buildDraft', draft: { step: 1 } })); // not a builder slot
  c.buildState = 'building';
  assert.ok(applyAction(c, { op: 'buildDraft', draft: { step: 2 } }) && c.buildDraft.step === 2);
  assert.ok(applyAction(c, { op: 'buildSubmit', character: { name: 'A', species: 'Elf' } }));
  assert.ok(c.buildState === 'pending' && c.species === 'Elf');
  assert.ok(!applyAction(c, { op: 'buildDraft', draft: { step: 3 } })); // waits for the DM now
  const e = sheet('B').character;
  e.buildState = 'building';
  assert.ok(applyAction(e, { op: 'buildSubmit', character: { name: 'B', maxHp: 12, items: [{ name: 'Torch', quantity: 10, weight: 1 }], coins: [5, 0, 0, 12, 0] } }));
  assert.ok(e.items.length === 1 && e.items[0].quantity === 10 && e.coins[3] === 12 && e.hp === e.maxHp);
});

test('limited-use spells', () => {
  const c = sheet('A').character;
  c.slotsMax = c.slotsMax.map(() => 0);
  c.pactSlots = 0;
  c.resources = [{ name: 'Fey Touched', max: 1, used: 0, shortRest: false }];
  c.spells = [{ name: 'Misty Step', level: 2, resource: 'Fey Touched' }, { name: 'Speak with Animals', level: 1, uses: 2, used: 0, shortRest: true }];
  assert.ok(applyAction(c, { op: 'cast', index: 1, level: 1, free: true }) && c.spells[1].used === 1);
  assert.ok(applyAction(c, { op: 'cast', index: 1, level: 1, free: true }));
  assert.ok(!applyAction(c, { op: 'cast', index: 1, level: 1, free: true }));
  assert.ok(applyAction(c, { op: 'cast', index: 0, level: 2, free: true }) && c.resources[0].used === 1);
  assert.ok(!applyAction(c, { op: 'cast', index: 0, level: 2, free: true }));
  assert.ok(applyAction(c, { op: 'spellUses', index: 1, used: 1 }) && c.spells[1].used === 1);
  assert.ok(applyAction(c, { op: 'rest', kind: 'short' }) && c.spells[1].used === 0 && c.resources[0].used === 1);
  editSheet(c, { spells: [{ name: 'Shield', level: 1, uses: 1, shortRest: true }] });
  assert.ok(c.spells[0].uses === 1 && c.spells[0].used === 0 && c.spells[0].shortRest);
});

test('party stash and gifts while the app is away (#385, #387)', () => {
  const sheet = (name, items, coins) => ({ character: { name, items, coins, infusions: [] } });
  const stash = { coins: [0, 0, 0, 10, 0], weight: 1.5, items: [{ name: 'Potion of Healing', quantity: 3, weight: 0.5 }] };
  const leif = { token: 'a', owner: Object.assign(sheet('Leif', [{ name: 'Potion of Healing', quantity: 1, weight: 0.5 }], [0, 0, 0, 2, 1]), { stash }) };
  const tenzin = { token: 'b', owner: Object.assign(sheet('Tenzin', [], [0, 0, 0, 0, 0]), { stash: JSON.parse(JSON.stringify(stash)) }) };
  const members = [leif, tenzin];
  assert.ok(applyShared(members, leif, { op: 'stashTake', index: 0, name: 'Potion of Healing', quantity: 2 }));
  assert.equal(leif.owner.character.items[0].quantity, 3); // the stacks merge
  assert.equal(leif.owner.stash.items[0].quantity, 1);
  assert.equal(tenzin.owner.stash.items[0].quantity, 1); // every copy of the stash changes
  assert.ok(!applyShared(members, leif, { op: 'stashTake', index: 0, name: 'Rope' })); // a stale page
  assert.ok(applyShared(members, leif, { op: 'stashCoins', coin: 3, amount: -4 }));
  assert.equal(leif.owner.character.coins[3], 6);
  assert.equal(tenzin.owner.stash.coins[3], 6);
  assert.ok(!applyShared(members, leif, { op: 'stashCoins', coin: 3, amount: -7 }));
  leif.owner.character.items.push({ name: 'Longsword', quantity: 1, weight: 3, equipped: true });
  assert.ok(applyShared(members, leif, { op: 'stashPut', index: 1, name: 'Longsword' }));
  assert.ok(!tenzin.owner.stash.items.find(x => x.name === 'Longsword').equipped);
  assert.equal(tenzin.owner.stash.weight, 3.5);
  // A gift: it moves at once and comes off the giver.
  assert.ok(applyShared(members, leif, { op: 'giveItem', index: 0, name: 'Potion of Healing', quantity: 1, to: 'Tenzin' }));
  assert.equal(leif.owner.character.items[0].quantity, 2);
  assert.equal(tenzin.owner.character.items[0].name, 'Potion of Healing');
  assert.ok(!applyShared(members, leif, { op: 'giveItem', index: 0, to: 'Leif' })); // not to yourself
  assert.ok(!applyShared(members, leif, { op: 'giveItem', index: 0, to: 'Nobody' }));
});

test('journal', () => {
  const c = { name: 'A', notes: '', items: [], coins: [0, 0, 0, 0, 0], customRolls: [] };
  assert.ok(!applyAction(c, { op: 'journalAdd', date: '2026-12-04', title: '', text: '' }));
  assert.ok(applyAction(c, { op: 'journalAdd', date: '2026-12-04', title: 'Session 1', text: 'We met.' }));
  assert.equal(c.journal.length, 1);
  assert.ok(applyAction(c, { op: 'journalEdit', index: 0, title: 'Session one', text: 'We met Elm.' }) && c.journal[0].text === 'We met Elm.');
  assert.equal(publicSheet({ character: c, rolls: [] }).character.journal.length, 0);
  assert.ok(!applyAction(c, { op: 'journalRemove', index: 3 }));
  assert.ok(applyAction(c, { op: 'journalRemove', index: 0 }) && c.journal.length === 0);
  assert.ok(applyAction(c, { op: 'questNote', quest: 'The bridge', text: 'Ask' }));
  assert.ok(!applyAction(c, { op: 'questNote', quest: 'The bridge', text: ' ' }));
});

test('active effects', () => {
  const c = sheet('A').character;
  assert.ok(applyAction(c, { op: 'addEffect', effect: { name: 'Bless', attack: '+1d4', concentration: true, bogus: 1 } }));
  assert.ok(applyAction(c, { op: 'addEffect', effect: { name: 'Haste', ac: 2, speedPercent: 200, until: 'long' } }));
  assert.ok(applyAction(c, { op: 'addEffect', effect: { name: 'Mage Armor', ac: 3, until: 'short' } }));
  assert.ok(!applyAction(c, { op: 'addEffect', effect: { ac: 1 } }));
  assert.deepEqual(c.effects[0], { name: 'Bless', source: '', attack: '+1d4', concentration: true });
  c.concentration = 'Bless';
  assert.ok(applyAction(c, { op: 'damage', amount: 1000 }) && c.concentration === '' && c.effects.length === 2); // 0 HP ends it
  assert.ok(applyAction(c, { op: 'rest', kind: 'short' }) && c.effects.length === 1);
  assert.ok(applyAction(c, { op: 'removeEffect', index: 0 }) && c.effects.length === 0);
  assert.ok(!applyAction(c, { op: 'removeEffect', index: 0 }));
});

test('item effects', () => {
  const c = sheet('A').character;
  c.items = [{ name: 'Ring of Protection', quantity: 1, weight: 0, equipped: true, attuned: false }];
  assert.ok(applyAction(c, { op: 'itemEffect', index: 0, effect: { name: 'Ring', ac: 1, save: '+1', abilitySet: [0, 0, 19, 0, 0, 0] }, needsAttunement: true }));
  assert.deepEqual(c.items[0].effect, { name: 'Ring', source: '', ac: 1, save: '+1', abilitySet: [0, 0, 19, 0, 0, 0] });
  assert.ok(c.items[0].needsAttunement);
  assert.ok(!applyAction(c, { op: 'itemEffect', index: 0, effect: { ac: 1 } }));
  assert.ok(applyAction(c, { op: 'itemEffect', index: 0, effect: null }) && !('effect' in c.items[0]));
});

test('effect durations', () => {
  const c = sheet('A').character;
  c.concentration = 'Bless';
  c.effects = [{ name: 'Bless', rounds: 10, concentration: true }, { name: 'Aid', rounds: 4800 }, { name: 'Mark' }];
  assert.ok(applyAction(c, { op: 'passTime', rounds: 10 }) && c.effects.length === 2 && c.concentration === '');
  assert.ok(!applyAction(c, { op: 'passTime', rounds: 0 }));
  assert.ok(applyAction(c, { op: 'rest', kind: 'short' }) && c.effects[0].rounds === 4190);
  assert.ok(applyAction(c, { op: 'rest', kind: 'long' }) && c.effects.length === 1 && c.effects[0].name === 'Mark');
});

test('initiative is for the DM', () => {
  const c = sheet('A').character;
  assert.ok(applyAction(c, { op: 'initiative', value: 12 }));
  assert.ok(!applyAction(c, { op: 'initiative', value: 'x' }));
  assert.ok(applyAction(c, { op: 'moveToken', col: 3, row: -1 }));
  assert.ok(!applyAction(c, { op: 'moveToken', col: 3 }));
});

test('wild shape damage', () => {
  const c = sheet('A').character;
  c.wildShape = { name: 'Brown Bear', ownHp: true, hp: 4, maxHp: 34 };
  assert.ok(applyAction(c, { op: 'heal', amount: 3 }) && c.wildShape.hp === 7 && c.hp === 20);
  assert.ok(applyAction(c, { op: 'damage', amount: 10 }) && !c.wildShape && c.hp === 17);
});

test('companions and wild shape', () => {
  const c = sheet('A').character;
  c.companions = [{ name: 'Owl', hp: 3, maxHp: 3, tempHp: 0, conditions: [] }];
  assert.ok(applyAction(c, { op: 'companionHp', index: 0, hp: 9, tempHp: 1 }) && c.companions[0].hp === 3 && c.companions[0].tempHp === 1);
  assert.ok(applyAction(c, { op: 'companionCondition', index: 0, name: 'Prone' }) && c.companions[0].conditions[0] === 'Prone');
  assert.ok(applyAction(c, { op: 'companionCondition', index: 0, name: 'Prone', add: false }) && c.companions[0].conditions.length === 0);
  c.edition = 2024;
  c.classes = [{ name: 'Druid', level: 5, hitDie: 8, hitDiceUsed: 0 }];
  assert.ok(applyAction(c, { op: 'wildShape', form: { name: 'Wolf', armorClass: 13, maxHp: 11, physical: [12, 15, 12], attacks: [{ name: 'Bite', toHit: '+4' }] } }));
  assert.ok(c.wildShape.name === 'Wolf' && !c.wildShape.ownHp && c.tempHp === 5 && c.wildShape.attacks[0].damage === '');
  assert.ok(applyAction(c, { op: 'wildShape', end: true }) && !c.wildShape);
});

test('rules match the app', () => {
  const c = sheet('A').character;
  assert.ok(applyAction(c, { op: 'damage', amount: 5 }) && c.hp === 15);
  assert.ok(applyAction(c, { op: 'heal', amount: 100 }) && c.hp === 24);
  assert.ok(applyAction(c, { op: 'cast', index: 0, level: 1 }) && c.slotsUsed[0] === 1);
  assert.ok(applyAction(c, { op: 'rest', kind: 'long' }) && c.slotsUsed[0] === 0 && c.resources[0].used === 0);
  assert.equal(c.classes[0].hitDiceUsed, 1);
  assert.ok(applyAction(c, { op: 'maxHpChange', value: 5 }) && c.hp === 29); // Aid
  assert.ok(applyAction(c, { op: 'heal', amount: 100 }) && c.hp === 29);
  assert.ok(applyAction(c, { op: 'maxHpChange', value: -10 }) && c.hp === 14); // a reduction caps HP
  assert.ok(applyAction(c, { op: 'rest', kind: 'long' }) && c.maxHpChange === 0 && c.hp === 24);
  assert.ok(applyAction(c, { op: 'prepare', name: 'Shield', level: 1, source: 'Wizard', prepared: true }));
  assert.ok(c.spells.some(s => s.name === 'Shield' && s.prepared && s.level === 1));
  assert.ok(applyAction(c, { op: 'prepare', name: 'shield', prepared: false }) && !c.spells.find(s => s.name === 'Shield').prepared);
  // A Fighter's spell (no class that prepares or copies spells) goes only on a level-up (#364).
  assert.ok(!applyAction(c, { op: 'removeSpell', name: 'Shield' }) && c.spells.some(s => s.name === 'Shield'));
  assert.ok(!applyAction(c, { op: 'prepare', name: 'Nope', prepared: false }));
  assert.ok(applyAction(c, { op: 'prepare', name: 'Mage Armor', level: 1, source: 'Wizard', prepared: false, spellbook: true }) && c.spells.find(s => s.name === 'Mage Armor').prepared === false);
  // A spell of the other edition is a second spell, kept apart by its edition.
  const before = c.spells.length;
  assert.ok(applyAction(c, { op: 'prepare', name: 'Mage Armor', level: 1, source: 'Wizard', prepared: true, edition: c.edition === 2014 ? 2024 : 2014 }) && c.spells.length === before + 1);
  assert.ok(applyAction(c, { op: 'removeSpell', name: 'Mage Armor', edition: c.edition === 2014 ? 2024 : 2014 }) && c.spells.length === before && c.spells.some(s => s.name === 'Mage Armor'));
  assert.ok(applyAction(c, { op: 'concentrate', name: 'Bless' }) && c.concentration === 'Bless');
  assert.ok(applyAction(c, { op: 'condition', name: 'Unconscious', add: true }) && c.concentration === '');
  assert.ok(applyAction(c, { op: 'exhaustion', level: 2 }) && c.exhaustion === 2);
  assert.ok(applyAction(c, { op: 'rest', kind: 'long' }) && c.exhaustion === 1);
  c.items = [{ name: 'Arrows', quantity: 3, weight: 0, equipped: false, attuned: false }];
  assert.ok(applyAction(c, { op: 'ammo', index: 0, delta: -1 }) && applyAction(c, { op: 'ammo', index: 0, delta: -1 }) && c.items[0].quantity === 1);
  assert.ok(applyAction(c, { op: 'ammo', index: 0, delta: 1 }) && c.items[0].quantity === 2 && c.items[0].spent === 1);
  assert.ok(applyAction(c, { op: 'recoverAmmo', index: 0 }) && c.items[0].quantity === 2 && c.items[0].spent === 0);
  assert.ok(applyAction(c, { op: 'trackAmmo', on: true }) && c.trackAmmo === true);
  c.classes = [{ name: 'Wizard', level: 3, hitDie: 6, hitDiceUsed: 0 }];
  c.features = [{ name: 'Arcane Recovery', source: 'Wizard 1', text: '' }];
  c.slotsUsed = [2, 1, 0, 0, 0, 0, 0, 0, 0];
  assert.ok(!applyAction(c, { op: 'recoverSlots', levels: [2, 1] })); // 3 levels: over the budget of 2
  assert.ok(applyAction(c, { op: 'recoverSlots', levels: [1, 1] }) && c.slotsUsed[0] === 0 && c.slotsUsed[1] === 1);
  assert.ok(!applyAction(c, { op: 'set', field: 'armorClass', value: 30 }));
  assert.ok(!applyAction(c, { op: 'coins', index: 9, value: 3 }));
});

test('money: add, spend with change from larger coins, pay with smaller ones', () => {
  const c = sheet('A').character;
  c.coins = [0, 0, 0, 5, 0];
  assert.ok(applyAction(c, { op: 'money', index: 1, amount: -3 }) && c.coins.join() === '0,7,0,4,0'); // 1 gp -> 10 sp, 7 kept
  assert.ok(applyAction(c, { op: 'money', index: 4, amount: 1 }) && c.coins[4] === 1);
  c.coins = [0, 25, 0, 0, 0];
  assert.ok(applyAction(c, { op: 'money', index: 3, amount: -2 }) && c.coins.join() === '0,5,0,0,0'); // 2 gp paid in sp
  assert.ok(!applyAction(c, { op: 'money', index: 3, amount: -1 }) && c.coins.join() === '0,5,0,0,0'); // not enough
  assert.ok(!applyAction(c, { op: 'money', index: 0, amount: 0 }));
});

test('typed damage applies defenses', () => {
  const c = sheet('A').character;
  c.hp = 30; c.tempHp = 0; c.resistances = ['Lightning']; c.immunities = ['Poison']; c.vulnerabilities = ['Fire'];
  c.effects = [{ name: 'Rage', resist: 'bludgeoning, piercing, slashing' }];
  assert.ok(applyAction(c, { op: 'damage', amount: 9, type: 'Lightning' }) && c.hp === 26);
  assert.ok(applyAction(c, { op: 'damage', amount: 9, type: 'poison' }) && c.hp === 26);
  assert.ok(applyAction(c, { op: 'damage', amount: 3, type: 'Fire' }) && c.hp === 20);
  assert.ok(applyAction(c, { op: 'damage', amount: 5, type: 'Slashing' }) && c.hp === 18);
  assert.ok(applyAction(c, { op: 'damage', amount: 5 }) && c.hp === 13);
});

test('artificer infusions', () => {
  const c = sheet('A').character;
  c.classes = [{ name: 'Artificer', level: 2, hitDie: 8, hitDiceUsed: 0 }];
  c.items = [{ name: 'Shield', quantity: 1 }, { name: 'Dagger', quantity: 1 }, { name: 'Rope', quantity: 1 }];
  for (const n of ['A', 'B', 'C', 'D']) assert.ok(applyAction(c, { op: 'infusion', learn: n }));
  assert.ok(!applyAction(c, { op: 'infusion', learn: 'E' })); // 4 known at level 2
  assert.ok(applyAction(c, { op: 'infusion', index: 0, item: 'Shield' }));
  assert.ok(!applyAction(c, { op: 'infusion', index: 1, item: 'Shield' })); // one per item
  assert.ok(applyAction(c, { op: 'infusion', index: 1, item: 'Dagger' }));
  assert.ok(!applyAction(c, { op: 'infusion', index: 2, item: 'Rope' })); // 2 infused items at level 2
  assert.ok(applyAction(c, { op: 'removeItem', index: 0 }) && c.infusions[0].item === '');
  assert.ok(applyAction(c, { op: 'infusion', forget: 3 }) && c.infusions.length === 3);
});

test('background details', () => {
  const c = {};
  assert.ok(applyAction(c, { op: 'details', field: 'eyes', value: 'Green' }) && c.details.eyes === 'Green');
  assert.ok(!applyAction(c, { op: 'details', field: 'playerToken', value: 'x' }));
  assert.ok(!applyAction(c, { op: 'details', field: 'eyes', value: 3 }));
});

test('weapon masteries', () => {
  const c = sheet('A').character;
  c.edition = 2024; c.classes = [{ name: 'Rogue', level: 3, hitDie: 8, hitDiceUsed: 0 }];
  assert.ok(applyAction(c, { op: 'masteries', list: ['dagger', 'Shortbow'] }));
  assert.deepEqual(c.masteries, ['Dagger', 'Shortbow']);
  assert.ok(!applyAction(c, { op: 'masteries', list: ['Dagger', 'Shortbow', 'Rapier'] })); // 2 for a Rogue
  assert.ok(!applyAction(c, { op: 'masteries', list: ['Torch'] }));
  c.edition = 2014;
  assert.ok(!applyAction(c, { op: 'masteries', list: [] }));
});

test('containers', () => {
  const c = sheet('A').character;
  c.items = [];
  for (const n of ['Backpack', 'Bag of Holding', 'Rope']) assert.ok(applyAction(c, { op: 'addItem', name: n }));
  assert.ok(c.items[0].box && c.items[1].box.weightless && !c.items[2].box);
  assert.ok(applyAction(c, { op: 'item', index: 2, container: 'Backpack' }) && c.items[2].container === 'Backpack');
  assert.ok(!applyAction(c, { op: 'item', index: 0, container: 'Rope' })); // not a container
  assert.ok(!applyAction(c, { op: 'item', index: 0, container: 'Backpack' })); // not into itself
  assert.ok(applyAction(c, { op: 'item', index: 0, container: 'Bag of Holding' }));
  assert.ok(!applyAction(c, { op: 'item', index: 1, container: 'Backpack' })); // a loop
  assert.ok(applyAction(c, { op: 'removeItem', index: 0 }) && c.items[1].container === '');
});

test('manage custom', () => {
  const c = sheet('A').character;
  c.features = []; c.resources = []; c.attacks = [];
  assert.ok(applyAction(c, { op: 'addCustom', kind: 'action', name: 'Tail Swipe', activation: 2, text: 'Swipe.', uses: 2 }));
  assert.equal(c.features[0].activation, 2);
  assert.equal(c.resources[0].max, 2);
  assert.ok(applyAction(c, { op: 'addCustom', kind: 'attack', name: 'Bite', toHit: '+5', damage: '1d6' }));
  assert.ok(applyAction(c, { op: 'addCustom', kind: 'spell', name: 'Glitter', level: 1 }) && c.spells.at(-1).prepared);
  assert.ok(!applyAction(c, { op: 'addCustom', kind: 'other', name: 'X' }));
  assert.ok(applyAction(c, { op: 'removeCustom', kind: 'action', index: 0 }) && !c.resources.length);
  assert.ok(applyAction(c, { op: 'removeCustom', kind: 'attack', index: 0 }) && !c.attacks.length);
});

test('snapshot requests wait for the app', () => {
  const c = sheet('A').character;
  assert.ok(applyAction(c, { op: 'snapshot', label: 'Before level 5' }));
  assert.ok(!applyAction(c, { op: 'snapshot', label: 5 }));
});

test('edit mode changes only the fields it has', () => {
  const c = sheet('A').character;
  c.languages = ['Common']; c.abilities = [10, 10, 10, 10, 10, 10]; c.saveProficient = [false, false, false, false, false, false];
  assert.ok(applyAction(c, { op: 'edit', character: { maxHp: 30, abilities: [10, 12, 10, 10, 10, 99], skills: { Arcana: 2, Nope: 1 },
                                                      spells: [{ name: 'Fireball', level: 3 }, { level: 1 }] } }));
  assert.equal(c.maxHp, 30);
  assert.deepEqual(c.abilities, [10, 12, 10, 10, 10, 30]);
  assert.deepEqual(c.skills, { Arcana: 2 });
  assert.deepEqual(c.languages, ['Common']);
  assert.equal(c.spells.length, 1);
  editSheet(c, { maxHp: 5 });
  assert.equal(c.hp, 5);
  assert.ok(!applyAction(c, { op: 'edit' }));
});

test('dice', () => {
  assert.equal(rollError('2d6+3'), '');
  assert.notEqual(rollError('2d6!'), '');
  const r = roll('4d6kh3+1', () => 0.5); // every die shows 4
  assert.equal(r.total, 13);
  assert.match(r.text, /4d6kh3 \[~4~, 4, 4, 4\] \+ 1 = 13/);
  assert.deepEqual(taleSpireRoll('Attack', '2d20kh1+5'),
                   { url: 'talespire://dice/Attack:2d20+5', dice: '2d20+5', note: 'advantage: keep the highest' });
  assert.equal(taleSpireRoll('', '4d6kh3'), null);
});

test('the app pushes, players read; others see the public sheet', async () => {
  assert.equal((await post('/api/push', {}, 'wrong')).status, 403);
  const owner = sheet('Icarus');
  const push = await post('/api/push', {
    page: '<html>page</html>', code: 'view5678', view: { combat: false }, feed: [], applied: 0,
    members: [{ token: 'tok1', owner, public: publicSheet(owner) }, { token: '', owner: null, public: sheet('Aurel') }],
  }, 'key123');
  assert.equal(push.status, 200);
  assert.equal(await (await call('/c/tok1/')).text(), '<html>page</html>');
  assert.equal((await call('/c/nope/')).status, 404);
  assert.equal((await call('/c/tok1')).status, 301);
  const own = await (await call('/c/tok1/live.json')).json();
  assert.equal(own.party[0].own, true);
  assert.equal(own.party[0].sheet.character.notes, 'secret plan');
  const shared = await (await call('/v/view5678/live.json')).json();
  assert.ok(shared.party.every(m => !m.own) && shared.party[0].sheet.character.notes === '');
  assert.equal((await call('/v/wrong/live.json')).status, 404);
});

test('actions the app refused reach only their player (#380)', async () => {
  const owner = sheet('Icarus');
  owner.refused = [{ id: 1800000000000, op: 'wildShape', reason: 'no Wild Shape uses left' }];
  assert.deepEqual(publicSheet(owner).refused, []);
  await post('/api/push', { applied: 0, members: [{ token: 'tok1', owner, public: publicSheet(owner) }] }, 'key123');
  const own = await (await call('/c/tok1/live.json')).json();
  assert.equal(own.party[0].sheet.refused[0].reason, 'no Wild Shape uses left');
  const shared = await (await call('/v/view5678/live.json')).json();
  assert.ok(shared.party.every(m => !(m.sheet.refused || []).length));
});

test('installable page: manifest named after the campaign, icon from the app (#334)', async () => {
  assert.equal((await (await call('/c/tok1/manifest.json')).json()).name, 'DnD Toolbox');
  assert.equal((await call('/c/tok1/icon.png')).status, 404);
  await post('/api/push', { view: { combat: false, appName: 'The Halting Problem' }, icon: btoa('\x89PNG') }, 'key123');
  const m = await (await call('/c/tok1/manifest.json')).json();
  assert.equal(m.name, 'The Halting Problem');
  assert.equal(m.start_url, './');
  assert.equal((await (await call('/v/view5678/manifest.json')).json()).name, 'The Halting Problem');
  const icon = await call('/c/tok1/icon.png');
  assert.equal(icon.headers.get('Content-Type'), 'image/png');
  assert.deepEqual([...icon.body], [0x89, 0x50, 0x4e, 0x47]); // the test's Response keeps the body as given
});

test('bundled sheet backgrounds are stored and served (#427)', async () => {
  assert.equal((await call('/c/tok1/bg-tavern.jpg')).status, 404);
  await post('/api/push', { backgrounds: { tavern: btoa('\xff\xd8\xff'), '../x': btoa('no') } }, 'key123');
  const bg = await call('/c/tok1/bg-tavern.jpg');
  assert.equal(bg.headers.get('Content-Type'), 'image/jpeg');
  assert.deepEqual([...bg.body], [0xff, 0xd8, 0xff]);
  assert.equal((await call('/c/tok1/bg-x.jpg')).status, 404);
});

test('level-up data is kept for players', async () => {
  assert.deepEqual(await (await call('/c/tok1/levelup.json')).json(), { classes: [], spells: {} });
  await post('/api/push', { levelUp: { classes: [{ name: 'Mage', hitDie: 6 }], spells: {} } }, 'key123');
  assert.equal((await (await call('/c/tok1/levelup.json')).json()).classes[0].name, 'Mage');
  assert.equal((await call('/v/view5678/levelup.json')).status, 404);
  // The builder's part is kept apart and served as builder.json.
  await post('/api/push', { levelUp: { classes: [], spells: {}, builder: { species: { 2024: [{ name: 'Elf' }] } } } }, 'key123');
  assert.ok(!('builder' in await (await call('/c/tok1/levelup.json')).json()));
  assert.equal((await (await call('/c/tok1/builder.json')).json()).species[2024][0].name, 'Elf');
  await post('/api/push', { levelUp: { classes: [], spells: {} } }, 'key123');
  assert.deepEqual(await (await call('/c/tok1/builder.json')).json(), {});
  // Spell details for Manage spells likewise, as spells.json.
  await post('/api/push', { levelUp: { classes: [], spells: {}, spellInfo: { '2014|Spark': { s: 'Cantrip', x: 'Zap.' } } } }, 'key123');
  assert.ok(!('spellInfo' in await (await call('/c/tok1/levelup.json')).json()));
  assert.equal((await (await call('/c/tok1/spells.json')).json())['2014|Spark'].x, 'Zap.');
});

test('portraits are kept for every page', async () => {
  assert.deepEqual(await (await call('/c/tok1/portraits.json')).json(), {});
  await post('/api/push', { portraits: { Icarus: 'data:image/png;base64,AAAA' } }, 'key123');
  assert.equal((await (await call('/v/view5678/portraits.json')).json()).Icarus, 'data:image/png;base64,AAAA');
});

test('while the app is away the Worker applies actions and keeps them for the app', async () => {
  const party = objects.get('campaign1234');
  party.appSeen = 0; // the app went away
  let r = await (await post('/c/tok1/action', { op: 'damage', amount: 4 })).json();
  assert.equal(r.ok, true);
  r = await (await post('/c/tok1/action', { op: 'roll', formula: '1d20+2', label: 'Stealth' })).json();
  const live = await (await call('/c/tok1/live.json')).json();
  assert.equal(live.party[0].sheet.character.hp, 16);
  assert.match(live.feed[0].text, /^Icarus: Stealth: 1d20 \[\d+\] \+ 2 = \d+$/);
  assert.equal(live.appOnline, false);
  // The app comes back: it gets both actions, applies them and pushes; the Worker doesn't apply them twice.
  const pulled = await (await post('/api/pull', { ack: 0 }, 'key123')).json();
  assert.equal(pulled.actions.length, 2);
  assert.ok(pulled.actions.every(a => a.offline));
  assert.match(pulled.actions[1].rolled, /^Stealth: 1d20/);
  const after = sheet('Icarus');
  after.character.hp = 16;
  await post('/api/push', { applied: 2, members: [{ token: 'tok1', owner: after, public: publicSheet(after) }] }, 'key123');
  assert.equal((await (await call('/c/tok1/live.json')).json()).party[0].sheet.character.hp, 16);
  // One the app hasn't applied yet is shown on top of what it pushed.
  party.appSeen = 0;
  await post('/c/tok1/action', { op: 'damage', amount: 1 });
  await post('/api/push', { applied: 2, members: [{ token: 'tok1', owner: after, public: publicSheet(after) }] }, 'key123');
  assert.equal((await (await call('/c/tok1/live.json')).json()).party[0].sheet.character.hp, 15);
  assert.equal((await (await post('/api/pull', { ack: 3 }, 'key123')).json()).actions.length, 0);
  // Already fetched but not applied yet: not sent again, not forgotten.
  party.appSeen = 0;
  await post('/c/tok1/action', { op: 'heal', amount: 1 });
  assert.equal((await (await post('/api/pull', { ack: 3, after: 4 }, 'key123')).json()).actions.length, 0);
  assert.equal((await (await post('/api/pull', { ack: 3 }, 'key123')).json()).actions.length, 1);
  await post('/api/pull', { ack: 4 }, 'key123');
  // Hit dice on a short rest heal while the app is away (the app reads the total back from the roll).
  party.appSeen = 0;
  const before = (await (await call('/c/tok1/live.json')).json()).party[0].sheet.character.hp;
  await post('/c/tok1/action', { op: 'roll', formula: '1d1+2', label: 'Hit dice (Fighter)', heal: true });
  const healed = (await (await call('/c/tok1/live.json')).json()).party[0].sheet.character.hp;
  assert.equal(healed, Math.min(before + 3, 24));
  await post('/c/tok1/action', { op: 'damage', amount: healed - before }); // back to where the next tests expect
  await post('/api/pull', { ack: 6 }, 'key123');
});

test('while the app is connected actions are only queued, and wake its pull', async () => {
  const party = objects.get('campaign1234');
  party.appSeen = Date.now();
  const waiting = post('/api/pull', { ack: 4, wait: true }, 'key123').then(r => r.json());
  await new Promise(r => setTimeout(r, 20));
  const reply = await (await post('/c/tok1/action', { op: 'roll', formula: '1d20', label: 'Init', taleSpire: true })).json();
  assert.equal(reply.dice, '1d20');
  const pulled = await waiting;
  assert.equal(pulled.actions.length, 1);
  assert.equal(pulled.actions[0].offline, false);
  assert.equal((await (await call('/c/tok1/live.json')).json()).party[0].sheet.character.hp, 16); // not applied here
  // The app's roller takes more than the Worker's: with the app here, the app decides.
  const fancy = await (await post('/c/tok1/action', { op: 'roll', formula: '2d6!', label: 'x' })).json();
  assert.equal(fancy.ok, true);
  party.appSeen = 0;
  const bad = await (await post('/c/tok1/action', { op: 'roll', formula: '2d6!', label: 'x' })).json();
  assert.equal(bad.ok, false);
});

test('pages wait for a change', async () => {
  const first = await (await call('/c/tok1/live.json')).json();
  const waiting = call('/c/tok1/live.json?v=' + first.v).then(r => r.json());
  await new Promise(r => setTimeout(r, 20));
  await post('/api/push', { feed: [{ time: '1', who: 'DM', text: 'x' }] }, 'key123');
  const next = await waiting;
  assert.notEqual(next.v, first.v);
  assert.equal(next.feed[0].who, 'DM');
});

test('actions the app never collected are applied once it is away', async () => {
  const party = objects.get('campaign1234');
  const before = party.data.seq;
  await post('/api/pull', { ack: before }, 'key123');
  party.appSeen = Date.now();
  await post('/c/tok1/action', { op: 'damage', amount: 5 }); // queued for the app...
  party.appSeen = 0;                                         // ...which goes away before collecting it
  const live = await (await call('/c/tok1/live.json')).json();
  assert.equal(live.party[0].sheet.character.hp, 11);
  const pulled = await (await post('/api/pull', { ack: before }, 'key123')).json();
  assert.ok(pulled.actions.length === 1 && pulled.actions[0].offline);
});

test('join by invite: short link, join page, requests for the app', async () => {
  const party = objects.get('campaign1234');
  const top = path => worker.fetch(new Request('https://dnd.example.workers.dev' + path), env);
  assert.equal((await top('/j/')).status, 200);
  assert.equal((await top('/j/ABC234')).status, 404); // no invite yet
  await post('/api/push', { joinPage: '<html>join</html>', invite: { code: 'ABC234', expires: 0,
    characters: [{ name: 'Aurel', line: 'Cleric 3' }], requests: { r9: { status: 'accepted', link: 'c/tok9/' } } } }, 'key123');
  let r = await top('/j/abc-234');
  assert.equal(r.status, 302);
  assert.equal(r.headers.get('Location'), '/p/campaign1234/j/ABC234/');
  assert.equal(await (await call('/j/ABC234/')).text(), '<html>join</html>');
  assert.equal((await call('/j/ABC234')).status, 301);
  let info = await (await call('/j/ABC234/info.json?r=r9')).json();
  assert.ok(info.open && info.characters[0].name === 'Aurel' && info.request.link === 'c/tok9/');
  assert.equal((await (await call('/j/WRONG1/info.json')).json()).open, false);
  // A request goes to the app like an action, with no token; the Worker never applies it.
  party.appSeen = Date.now();
  const before = party.data.seq;
  assert.equal((await (await post('/j/ABC234/join', { player: 'Ana', character: 'Vex' })).json()).ok, false);
  assert.equal((await (await post('/j/ABC234/join', { player: ' ', character: '' })).json()).ok, false);
  const joined = await (await post('/j/ABC234/join', { player: 'Ana', character: 'Aurel' })).json();
  assert.ok(joined.ok && joined.id.length === 16);
  assert.equal((await (await call('/j/ABC234/info.json?r=' + joined.id)).json()).request.status, 'pending');
  party.appSeen = 0;
  await call('/c/tok1/live.json'); // catches up on actions the app missed: not join requests
  const pulled = await (await post('/api/pull', { ack: before }, 'key123')).json();
  assert.equal(pulled.actions.length, 1);
  assert.ok(pulled.actions[0].token === '' && !pulled.actions[0].offline);
  assert.deepEqual(JSON.parse(pulled.actions[0].body), { op: 'join', id: joined.id, player: 'Ana', character: 'Aurel' });
  await post('/api/pull', { ack: party.data.seq }, 'key123');
  // A new code: the old one stops working. Expired, or off: nothing works.
  await post('/api/push', { invite: { code: 'XYZ789', expires: 0, characters: [], requests: {} } }, 'key123');
  assert.equal((await top('/j/ABC234')).status, 404);
  assert.equal((await top('/j/XYZ789')).status, 302);
  assert.equal((await (await call('/j/ABC234/info.json')).json()).open, false);
  await post('/api/push', { invite: { code: 'XYZ789', expires: 1000, characters: [], requests: {} } }, 'key123');
  assert.equal((await top('/j/XYZ789')).status, 404);
  info = await (await call('/j/XYZ789/info.json')).json();
  assert.ok(!info.open && info.reason === 'expired');
  assert.equal((await (await post('/j/XYZ789/join', { player: 'Bo', character: '' })).json()).ok, false);
  await post('/api/push', { invite: null }, 'key123');
  assert.equal((await top('/j/XYZ789')).status, 404);
});

test('whispers reach the app while it is online, and are off while it is away (#393)', async () => {
  const party = objects.get('campaign1234');
  party.appSeen = 0; // away
  let r = await (await post('/c/tok1/action', { op: 'whisper', text: 'psst' })).json();
  assert.equal(r.ok, false);
  assert.match(r.error, /whispers are off/);
  const before = (await (await post('/api/pull', { ack: 0 }, 'key123')).json()).actions.length;
  party.appSeen = Date.now(); // back
  r = await (await post('/c/tok1/action', { op: 'whisper', text: 'psst' })).json();
  assert.equal(r.ok, true);
  const pulled = (await (await post('/api/pull', { ack: 0 }, 'key123')).json()).actions;
  assert.equal(pulled.length, before + 1);
  assert.equal(JSON.parse(pulled[pulled.length - 1].body).text, 'psst');
  assert.ok(!pulled[pulled.length - 1].offline);
  assert.ok(!(await (await call('/c/tok1/live.json')).json()).feed.some(x => /psst/.test(x.text))); // private
});

test("a player's own background picture goes to the app in pieces and is served back (#428)", async () => {
  const big = new Uint8Array(250 * 1024).map((_, i) => i % 251); big[0] = 0xff; big[1] = 0xd8;
  let b64 = ''; for (let i = 0; i < big.length; i += 0x8000) b64 += String.fromCharCode(...big.subarray(i, i + 0x8000));
  b64 = btoa(b64);
  const party = objects.get('campaign1234');
  party.appSeen = 0; // away: uploads are off
  assert.match((await (await post('/c/tok1/action', { op: 'lookUpload', data: 'data:image/jpeg;base64,/9j/' })).json()).error, /off until/);
  party.appSeen = Date.now(); // back
  const r = await (await post('/c/tok1/action', { op: 'lookUpload', data: 'data:image/jpeg;base64,' + b64 })).json();
  assert.equal(r.ok, true);
  const pulled = await (await post('/api/pull', { ack: 0 }, 'key123')).json();
  const entry = pulled.actions.find(x => JSON.parse(x.body).op === 'lookUpload');
  const upload = JSON.parse(entry.body).upload;
  assert.ok(/^u\d+$/.test(upload) && !entry.body.includes(b64.slice(0, 50))); // only the id is in the log
  assert.equal((await (await post('/api/upload', { upload }, 'key123')).json()).data, b64);
  assert.equal((await (await post('/api/upload', { upload }, 'key123')).json()).data, null); // gone after
  await post('/api/push', { portraits: { Icarus: 'data:image/png;base64,AA', '#bg:own-0011aabb': b64 } }, 'key123');
  const served = await call('/c/tok1/bg-own-0011aabb.jpg');
  assert.equal(served.headers.get('Content-Type'), 'image/jpeg');
  assert.equal(served.body.length, big.length);
  assert.ok(!(await (await call('/c/tok1/portraits.json')).text()).includes('#bg:'));
});

test('a problem report is kept for the app, also while it is away, with its picture in pieces (#461)', async () => {
  const party = objects.get('campaign1234');
  party.appSeen = 0; // away: reports still go through
  assert.match((await (await post('/c/tok1/action', { op: 'report', note: '  ' })).json()).error, /Say what happened/);
  const sheetBefore = JSON.stringify((await (await call('/c/tok1/live.json')).json()).sheets);
  const r = await (await post('/c/tok1/action', { op: 'report', note: 'Blank HP', view: 'Actions', device: 'Safari',
    picture: 'data:image/jpeg;base64,/9j/AAEC' })).json();
  assert.equal(r.ok, true);
  assert.equal(JSON.stringify((await (await call('/c/tok1/live.json')).json()).sheets), sheetBefore); // untouched
  party.appSeen = Date.now();
  const pulled = await (await post('/api/pull', { ack: 0 }, 'key123')).json();
  const entry = pulled.actions.find(x => JSON.parse(x.body).op === 'report');
  const body = JSON.parse(entry.body);
  assert.equal(body.note, 'Blank HP');
  assert.ok(!entry.offline && /^u\d+$/.test(body.upload) && !('picture' in body));
  assert.equal((await (await post('/api/upload', { upload: body.upload }, 'key123')).json()).data, '/9j/AAEC');
});

test('security review: limits, headers and the sync key (#462)', async () => {
  const party = objects.get('campaign1234');
  party.appSeen = Date.now();
  party.rate.clear();
  // The sync key must match exactly.
  assert.equal((await post('/api/pull', { ack: 0 }, 'key12')).status, 403);
  assert.equal((await post('/api/pull', { ack: 0 }, 'key1234')).status, 403);
  assert.equal((await post('/api/pull', { ack: 0 })).status, 403);
  // Every reply: no Referer, no sniffing.
  const page = await call('/c/tok1/live.json');
  assert.equal(page.headers.get('Referrer-Policy'), 'no-referrer');
  assert.equal(page.headers.get('X-Content-Type-Options'), 'nosniff');
  // Big actions are refused, but for pictures.
  const big = 'a'.repeat(310 * 1024);
  assert.match((await (await post('/c/tok1/action', { op: 'notes', text: big })).json()).error, /too big/);
  assert.equal((await (await post('/c/tok1/action', { op: 'report', note: 'x', view: big })).json()).ok, true);
  // At most 10 pictures wait for the app; past that a report goes without its picture.
  const before = (await (await post('/api/pull', { ack: 0 }, 'key123')).json()).seq;
  await post('/api/pull', { ack: before }, 'key123'); // everything taken: no pictures waiting
  for (let i = 0; i < 10; i++)
    assert.equal((await (await post('/c/tok1/action', { op: 'lookUpload', data: 'data:image/jpeg;base64,/9j/' })).json()).ok, true);
  assert.match((await (await post('/c/tok1/action', { op: 'lookUpload', data: 'data:image/jpeg;base64,/9j/' })).json()).error, /Too many pictures/);
  assert.equal((await (await post('/c/tok1/action', { op: 'report', note: 'n', picture: 'data:image/jpeg;base64,/9j/' })).json()).ok, true);
  let pulled = await (await post('/api/pull', { ack: before }, 'key123')).json();
  assert.ok(!('upload' in JSON.parse(pulled.actions.at(-1).body)));
  // Acknowledged entries take their waiting pictures along.
  const first = JSON.parse(pulled.actions[0].body).upload;
  assert.ok(await party.storage.get('up:' + first + ':n'));
  await post('/api/pull', { ack: pulled.seq }, 'key123');
  assert.equal(await party.storage.get('up:' + first + ':n'), undefined);
  assert.equal(party.waitingPictures(), 0);
  // A link may send RATE_ACTIONS actions in a window, then waits.
  party.rate.clear();
  let refused = 0;
  for (let i = 0; i < 70; i++) if ((await post('/c/tok1/action', { op: 'inspiration', value: true })).status === 429) ++refused;
  assert.equal(refused, 10);
  party.rate.clear();
  // Join requests: 10 a minute.
  party.data.invite = { code: 'ABC234', expires: 0, characters: [], requests: { abc: { status: 'accepted' } } };
  party.joins = [];
  let joined = 0;
  for (let i = 0; i < 12; i++) if ((await (await post('/j/ABC234/join', { player: 'P' + i })).json()).ok) ++joined;
  assert.equal(joined, 10);
  // Request lookups only find real requests.
  const info = await (await call('/j/ABC234/info.json?r=__proto__')).json();
  assert.deepEqual(info.request, { status: 'pending' });
  party.joins = [];
  await post('/api/pull', { ack: (await (await post('/api/pull', { ack: 0 }, 'key123')).json()).seq }, 'key123');
});

// The player actions shared with the app's tests (tests/fixtures/player_actions.json, run by dnd_tests too): the
// worker's applyAction must do what core applyPlayerAction does (#324).
test('player actions match the app (shared fixture)', async () => {
  const { readFile } = await import('node:fs/promises');
  const fixture = JSON.parse(await readFile(new URL('../fixtures/player_actions.json', import.meta.url), 'utf8'));
  const at = (obj, path) => path.split('.').reduce((v, k) => (v == null ? undefined : v[Array.isArray(v) ? Number(k) : k]), obj);
  const problems = [];
  for (const kase of fixture.cases) {
    const c = structuredClone(fixture.page);
    let ok = false;
    for (const step of kase.steps) ok = applyAction(c, structuredClone(step));
    if (kase.expect === null) {
      if (ok) problems.push(kase.name + ': should be refused');
      continue;
    }
    if (!ok) { problems.push(kase.name + ': refused'); continue; }
    for (const [path, value] of Object.entries(kase.expect))
      if (JSON.stringify(at(c, path)) !== JSON.stringify(value))
        problems.push(`${kase.name}: ${path} is ${JSON.stringify(at(c, path))}, expected ${JSON.stringify(value)}`);
  }
  assert.ok(fixture.cases.length >= 30);
  assert.deepEqual(problems, []);
});

let failed = 0;
for (const [name, fn] of tests) {
  try { await fn(); console.log('[ OK ] ' + name); } catch (e) { ++failed; console.log('[FAIL] ' + name + '\n' + e.stack); }
}
console.log(tests.length + ' tests, ' + failed + ' failed');
process.exit(failed ? 1 : 0);
