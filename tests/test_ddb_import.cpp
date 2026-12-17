#include "test_framework.h"

#include <nlohmann/json.hpp>

#include "core/ability_scores.h"
#include "core/ddb_import.h"

#include <algorithm>

// A small made-up character in D&D Beyond's format: a Fighter 3 / Wizard 2 half-elf.
static const char* kDdbCharacter = R"j({"success":true,"data":{
 "id":123456,"name":"Test Hero","username":"tester","alignmentId":2,"currentXp":2700,
 "decorations":{"avatarUrl":"https://example.com/a.png"},
 "baseHitPoints":30,"bonusHitPoints":null,"overrideHitPoints":null,"removedHitPoints":5,"temporaryHitPoints":3,
 "inspiration":true,"deathSaves":{"failCount":1,"successCount":2},"conditions":[{"id":11,"level":null},{"id":4,"level":2}],
 "stats":[{"id":1,"value":15},{"id":2,"value":14},{"id":3,"value":13},{"id":4,"value":12},{"id":5,"value":10},{"id":6,"value":8}],
 "bonusStats":[{"id":1,"value":null},{"id":2,"value":null},{"id":3,"value":null},{"id":4,"value":null},{"id":5,"value":null},{"id":6,"value":null}],
 "overrideStats":[{"id":1,"value":null},{"id":2,"value":null},{"id":3,"value":null},{"id":4,"value":null},{"id":5,"value":null},{"id":6,"value":null}],
 "race":{"fullName":"Half-Elf","weightSpeeds":{"normal":{"walk":30}},"racialTraits":[
   {"definition":{"name":"Age","description":"<p>Old.</p>"}},
   {"definition":{"name":"Darkvision","description":"<p>You can see in dim light within 60 feet of you.</p>"}},
   {"definition":{"name":"Fey Ancestry","description":"<p>You have <strong>advantage</strong> on saves against being charmed.</p>"}}]},
 "background":{"definition":{"name":"Soldier","featureName":"Military Rank","featureDescription":"<p>Rank &amp; file.</p>"}},
 "classes":[
  {"id":1,"level":3,"isStartingClass":true,"hitDiceUsed":1,
   "definition":{"name":"Fighter","hitDice":10,"canCastSpells":false,"sources":[{"sourceId":1}]},
   "subclassDefinition":{"name":"Champion"},
   "classFeatures":[{"definition":{"id":10,"name":"Proficiencies","requiredLevel":1,"description":""}},
                    {"definition":{"id":11,"name":"Second Wind","requiredLevel":1,"description":"<p>Heal.</p>"}},
                    {"definition":{"id":12,"name":"Extra Attack","requiredLevel":5,"description":"<p>Two.</p>"}}]},
  {"id":2,"level":2,"isStartingClass":false,"hitDiceUsed":0,
   "definition":{"name":"Wizard","hitDice":6,"canCastSpells":true,"spellCastingAbilityId":4,"sources":[{"sourceId":1}]},
   "classFeatures":[{"definition":{"id":20,"name":"Proficiencies","requiredLevel":1,"description":""}}]}],
 "modifiers":{
  "race":[{"type":"bonus","subType":"charisma-score","fixedValue":2,"componentId":1},
          {"type":"bonus","subType":"dexterity-score","fixedValue":1,"componentId":1},
          {"type":"language","subType":"elvish","friendlySubtypeName":"Elvish","componentId":1},
          {"type":"resistance","subType":"lightning","friendlySubtypeName":"Lightning","componentId":1},
          {"type":"advantage","subType":"dexterity-saving-throws","restriction":"against effects you can see","componentId":1},
          {"type":"sense","subType":"darkvision","fixedValue":60,"friendlySubtypeName":"Darkvision","componentId":1}],
  "class":[{"type":"proficiency","subType":"strength-saving-throws","friendlySubtypeName":"Strength Saving Throws","componentId":10,"availableToMulticlass":false},
           {"type":"proficiency","subType":"constitution-saving-throws","componentId":10,"availableToMulticlass":false},
           {"type":"proficiency","subType":"heavy-armor","friendlySubtypeName":"Heavy Armor","componentId":10,"availableToMulticlass":true},
           {"type":"proficiency","subType":"martial-weapons","friendlySubtypeName":"Martial Weapons","componentId":10,"availableToMulticlass":true},
           {"type":"proficiency","subType":"athletics","componentId":10,"availableToMulticlass":false},
           {"type":"proficiency","subType":"intelligence-saving-throws","componentId":20,"availableToMulticlass":false},
           {"type":"proficiency","subType":"daggers","friendlySubtypeName":"Daggers","componentId":20,"availableToMulticlass":false},
           {"type":"proficiency","subType":"choose-a-fighter-skill","componentId":10}],
  "background":[{"type":"expertise","subType":"perception","componentId":5},
                {"type":"proficiency","subType":"vehicles-land","friendlySubtypeName":"Vehicles (Land)","componentId":5},
                {"type":"proficiency","subType":"harp","friendlySubtypeName":"Harp","componentId":5}],
  "item":[{"type":"bonus","subType":"armor-class","fixedValue":1,"componentId":900},
          {"type":"bonus","subType":"hit-points","fixedValue":10,"componentId":901}],
  "feat":[],"condition":[]},
 "inventory":[
  {"equipped":true,"isAttuned":true,"quantity":1,"definition":{"id":900,"name":"Ring of Protection","canAttune":true,"filterType":"Ring"}},
  {"equipped":false,"isAttuned":false,"quantity":1,"definition":{"id":901,"name":"Amulet of Health-ish","canAttune":false,"filterType":"Wondrous item"}},
  {"equipped":true,"quantity":1,"definition":{"id":3,"name":"Chain Mail","armorClass":16,"armorTypeId":3,"weight":55,"filterType":"Armor"}},
  {"equipped":true,"quantity":1,"definition":{"id":4,"name":"Shield","armorClass":2,"armorTypeId":4,"weight":6,"filterType":"Armor"}},
  {"equipped":true,"quantity":1,"definition":{"id":5,"name":"Longsword","filterType":"Weapon","categoryId":2,"attackType":1,"type":"Longsword","rarity":"Uncommon","cost":15,"description":"<p>A <strong>fine</strong> blade.</p>",
    "damage":{"diceString":"1d8"},"damageType":"Slashing","range":5,"longRange":5,"properties":[{"name":"Versatile"}],
    "grantedModifiers":[{"type":"bonus","subType":"magic","fixedValue":1}]}},
  {"equipped":false,"quantity":20,"definition":{"id":6,"name":"Dagger","filterType":"Weapon","categoryId":1,"attackType":1,"type":"Dagger",
    "damage":{"diceString":"1d4"},"damageType":"Piercing","range":20,"longRange":60,"properties":[{"name":"Finesse"},{"name":"Thrown"}]}},
  {"id":70,"containerEntityId":123456,"equipped":false,"quantity":1,"definition":{"id":7,"name":"Bag of Holding","filterType":"Wondrous item","weight":15,"isContainer":true,"capacityWeight":500,"weightMultiplier":0}},
  {"id":71,"containerEntityId":70,"equipped":false,"quantity":2,"definition":{"id":8,"name":"Potion of Healing","filterType":"Potion","weight":0.5}}],
 "currencies":{"cp":1,"sp":2,"ep":0,"gp":30,"pp":4},
 "spellSlots":[{"level":1,"used":2,"available":0}],"pactMagic":[],
 "classSpells":[{"characterClassId":2,"spells":[{"definition":{"name":"Shield","level":1},"prepared":true,"alwaysPrepared":false},
                                                {"definition":{"name":"Fire Bolt","level":0},"prepared":false,"alwaysPrepared":false}]}],
 "spells":{"race":[{"definition":{"name":"Dancing Lights","level":0}}],"class":null},
 "actions":{"class":[{"name":"Second Wind","limitedUse":{"maxUses":1,"numberUsed":1,"resetType":1}}],
            "race":[{"name":"Fire Breath","dice":{"diceString":"2d6"},"damageTypeId":7,"saveStatId":2,"abilityModifierStatId":3,
                     "range":{"aoeSize":15},"description":"<p>Exhale fire.</p>","limitedUse":{"maxUses":0,"useProficiencyBonus":true,"resetType":2,"numberUsed":0}}]},
 "feats":[{"definition":{"name":"Alert","description":"<ul><li>+5 initiative</li><li>No surprise</li></ul>"}}],
 "customItems":[{"id":9,"name":"Arcane Focus (Flare Gun)","description":"<p>Shoots sparks.</p>","weight":2,"cost":null,"quantity":1,"notes":"From Gramps"},{"id":10,"name":"Harp","quantity":null}],
 "customProficiencies":[{"name":"Dwarvish","type":3}],"customSenses":[],
 "traits":{"personalityTraits":"Brave.","ideals":null},"notes":{"backstory":"From the north.","otherNotes":null}
}})j";

TEST(ddb_character_id) {
    CHECK(dnd::ddbCharacterId("https://www.dndbeyond.com/characters/109440866") == std::string("109440866"));
    CHECK(dnd::ddbCharacterId("https://www.dndbeyond.com/characters/42424242/AbCd") == std::string("42424242"));
    CHECK(dnd::ddbCharacterId(" 5551234 ") == std::string("5551234"));
    CHECK(!dnd::ddbCharacterId("https://www.dndbeyond.com/campaigns/"));
    CHECK(dnd::ddbCharacterApiUrl("12345").find("character-service.dndbeyond.com") != std::string::npos);
}

TEST(ddb_import_character) {
    std::string error;
    const auto c = dnd::characterFromDdb(kDdbCharacter, &error);
    CHECK(c.has_value());
    if (!c) return;
    CHECK(c->name == "Test Hero" && c->player == "tester" && c->ddbId == "123456" && c->species == "Half-Elf");
    CHECK(c->background == "Soldier" && c->alignment == "Neutral Good" && c->edition == 2014);
    CHECK(c->classes.size() == 2 && c->classes[0].name == "Fighter" && c->classes[0].subclass == "Champion");
    CHECK(c->classes[0].hitDie == 10 && c->classes[0].hitDiceUsed == 1 && c->level() == 5);
    // Scores include racial bonuses.
    CHECK(c->abilities[dnd::Dex] == 15 && c->abilities[dnd::Cha] == 10 && c->abilities[dnd::Str] == 15);
    // Saves from the starting class only; Wizard's daggers don't come with the multiclass.
    CHECK(c->saveProficient[dnd::Str] && c->saveProficient[dnd::Con] && !c->saveProficient[dnd::Int]);
    CHECK(c->skillLevel("Athletics") == 1 && c->skillLevel("Perception") == 2);
    CHECK(c->weaponProficiencies.size() == 1 && c->weaponProficiencies[0] == "Martial Weapons");
    // What the species and background gave, for Manage character (#356).
    const auto origin = nlohmann::json::parse(c->origin);
    CHECK(origin["species"]["name"] == "Half-Elf" && origin["species"]["bonus"]["cha"] == 2 &&
          origin["species"]["bonus"]["dex"] == 1 && origin["species"]["languages"][0] == "Elvish" &&
          origin["species"]["darkvision"] == 60 && origin["species"]["speed"] == 30 &&
          origin["species"]["spells"][0] == "Dancing Lights");
    CHECK(origin["background"]["name"] == "Soldier" && origin["background"]["features"][0] == "Military Rank");
    CHECK(origin["base"][0] == 15 && origin["base"][5] == 8 && origin["improvements"]["bonus"].is_object());
    CHECK(c->toolProficiencies.size() == 2 && c->toolProficiencies[1] == "Harp" && c->languages.size() == 2 &&
          c->senses[0] == "Darkvision 60 ft.");
    // Chain mail 16 + shield 2 + attuned ring 1; the unequipped amulet's HP doesn't count.
    CHECK(c->armorClass == 19);
    CHECK(c->maxHp == 35 && c->hp == 30 && c->tempHp == 3); // 30 + CON 1 x 5
    // Alert with no initiative modifier in this export: the feat adds its +5 (#372); a real export's modifier sets
    // the override instead.
    CHECK(c->speed == 30 && c->initiative() == 2 + 5 && c->passivePerception() == 16);
    CHECK(c->inspiration && c->deathSaveSuccesses == 2 && c->deathSaveFailures == 1);
    CHECK(c->conditions.size() == 2 && c->conditions[0] == "Poisoned" && c->conditions[1] == "Exhaustion 2");
    // Fighter (non-caster) + Wizard 2 -> 3 first-level slots, 2 used.
    CHECK(c->slotsMax[0] == 3 && c->slotsUsed[0] == 2 && c->spellcastingAbility == "int");
    CHECK(c->spells.size() == 3 && c->spells[0].source == "Wizard" && c->spells[1].prepared);
    CHECK(c->coins[3] == 30 && c->coins[4] == 4 && c->items.size() == 10);
    CHECK(c->resistances == std::vector<std::string>{"Lightning"} && c->immunities.empty()); // the Defenses box
    CHECK(c->saveNotes == std::vector<std::string>{"Advantage on Dexterity saving throws against effects you can see"});
    // What D&D Beyond knows about each item: attunement, type line, properties, cost, description.
    CHECK(c->items[0].needsAttunement && c->items[0].attuned && !c->items[1].needsAttunement);
    CHECK(c->items[4].type == "Weapon (longsword)" && c->items[4].rarity == "Uncommon" &&
          c->items[4].properties == "Versatile" && c->items[4].cost == "15 gp" &&
          c->items[4].description.find("**fine** blade.") != std::string::npos);
    CHECK(c->items[2].type == "Armor" && c->items[2].cost.empty());
    // Containers: the bag holds the potions, which weigh nothing in it.
    CHECK(c->items[6].capacity == 500 && c->items[6].weightless && c->items[6].container.empty());
    CHECK(c->items[7].container == "Bag of Holding");
    // Longsword +1: STR 2 + prof 3 + 1; dagger is finesse (DEX 2) and not proficient.
    CHECK(c->attacks.size() == 3);
    CHECK(c->attacks[0].name == "Longsword" && c->attacks[0].toHit == "+6" && c->attacks[0].damage == "1d8+3 slashing");
    CHECK(c->attacks[1].toHit == "+2" && c->attacks[1].range == "20/60 ft.");
    CHECK(c->attacks[2].name == "Fire Breath" && c->attacks[2].toHit == "DC 12 DEX" &&
          c->attacks[2].damage == "2d6 fire");
    // Custom items.
    const auto flare = std::find_if(c->items.begin(), c->items.end(),
                                    [](const dnd::CharacterItem& i) { return i.name == "Arcane Focus (Flare Gun)"; });
    CHECK(flare != c->items.end() && flare->type == "Custom" && flare->weight == 2 && flare->quantity == 1);
    CHECK(flare->description == "Shoots sparks." && flare->notes == "From Gramps" && flare->cost.empty());
    CHECK(std::any_of(c->items.begin(), c->items.end(), [](const dnd::CharacterItem& i) { return i.name == "Harp"; }));
    // An attack no feature explains keeps D&D Beyond's description as a feature.
    const auto breath = std::find_if(c->features.begin(), c->features.end(),
                                     [](const dnd::CharacterFeature& f) { return f.name == "Fire Breath"; });
    CHECK(breath != c->features.end() && breath->source == "Species" && breath->text == "Exhale fire.");
    CHECK(c->resources.size() == 2 && c->resources[0].shortRest && c->resources[0].used == 1 &&
          c->resources[1].max == 3);
    // Features up to the class level, minus bookkeeping ones.
    bool secondWind = false, extraAttack = false, age = false, alert = false, rank = false;
    for (const auto& f : c->features) {
        secondWind |= f.name == "Second Wind";
        extraAttack |= f.name == "Extra Attack";
        age |= f.name == "Age";
        alert |= f.name == "Alert" && f.text.find("- +5 initiative") != std::string::npos;
        rank |= f.name == "Military Rank" && f.text == "Rank & file.";
    }
    CHECK(secondWind && !extraAttack && !age && alert && rank);
    CHECK(c->details.traits == "Brave." && c->details.backstory == "From the north." && c->details.ideals.empty());
    CHECK(dnd::characterHasSheet(*c));

    CHECK(!dnd::characterFromDdb(R"({"success":false,"message":"Character is private"})", &error));
    CHECK(error == "Character is private");
}

TEST(ddb_senses_from_set_base_and_traits) {
    std::string json = kDdbCharacter;
    const std::string modifier = R"("type":"sense","subType":"darkvision")";
    const auto at = json.find(modifier);
    CHECK(at != std::string::npos);
    // A species whose darkvision is a "set-base" modifier.
    std::string setBase = json;
    setBase.replace(at, modifier.size(), R"("type":"set-base","subType":"darkvision")");
    auto c = dnd::characterFromDdb(setBase);
    CHECK(c && c->senses.size() == 1 && c->senses[0] == "Darkvision 60 ft.");
    // No modifier at all: the Darkvision trait's text gives the range.
    std::string traitOnly = json;
    traitOnly.replace(at, modifier.size(), R"("type":"bonus","subType":"none")");
    c = dnd::characterFromDdb(traitOnly);
    CHECK(c && c->senses.size() == 1 && c->senses[0] == "Darkvision 60 ft.");
}

TEST(ddb_half_proficiency_and_overrides) {
    std::string json = kDdbCharacter;
    // Half proficiency rounded up on Dexterity checks, and Performance set to expertise by hand.
    const std::string at = R"("modifiers":{)";
    json.replace(json.find(at), at.size(),
                 R"("characterValues":[{"typeId":26,"value":4,"valueId":"18","valueTypeId":"1958004211"}],)"
                 R"("modifiers":{)");
    const std::string feat = R"("feat":[])";
    json.replace(json.find(feat), feat.size(),
                 R"("feat":[{"type":"half-proficiency-round-up","subType":"dexterity-ability-checks"}])");
    const auto c = dnd::characterFromDdb(json);
    CHECK(c.has_value());
    CHECK(c->skillLevel("Performance") == 2);
    CHECK(c->skillHalf("Stealth") == 2 && c->skillHalf("Sleight of Hand") == 2 && c->skillHalf("Arcana") == 0);
    // Half the proficiency bonus, rounded up.
    CHECK(c->skillBonus("Stealth") == c->modifier(dnd::Dex) + (c->proficiencyBonus() + 1) / 2);
}

// Everything else D&D Beyond sends that the sheet uses (#351): item charges, tags and homebrew, lifestyle, settings,
// write-ups, picked options, level scales, action timing and homebrew spells.
TEST(ddb_import_keeps_the_rest) {
    std::string json = kDdbCharacter;
    const auto put = [&json](const std::string& at, const std::string& with) {
        const auto i = json.find(at);
        CHECK(i != std::string::npos);
        if (i != std::string::npos) json.replace(i, at.size(), with);
    };
    put(R"("name":"Potion of Healing","filterType":"Potion","weight":0.5})",
        R"("name":"Condenser","filterType":"Wondrous item","isHomebrew":true,"tags":["Utility","Damage"]},)"
        R"("limitedUse":{"maxUses":4,"numberUsed":3,"resetType":"Dawn","resetTypeDescription":"<p>Regains 1d4 charges at dawn.</p>"})");
    put(R"("currencies":)",
        R"("lifestyleId":5,"preferences":{"hitPointType":2,"encumbranceType":3,"ignoreCoinWeight":false},)"
        R"("options":{"class":[{"componentId":11,"definition":{"name":"(3rd Level) Water Whip","description":"<p>A whip.</p>"}}],)"
        R"("feat":[],"race":[{"componentId":31,"definition":{"name":"Wisdom","description":"<p>Wis.</p>"}}]},"currencies":)");
    put(R"({"definition":{"id":11,"name":"Second Wind","requiredLevel":1,"description":"<p>Heal.</p>"}})",
        R"({"definition":{"id":11,"name":"Second Wind","requiredLevel":1,"description":"<p>Heal.</p>"},"levelScale":{"description":"1d10"}})");
    put(R"({"definition":{"name":"Fey Ancestry",)", R"({"definition":{"id":31,"name":"Fey Ancestry",)");
    put(R"("fullName":"Half-Elf",)", R"("fullName":"Half-Elf","description":"<p>Two worlds.</p>",)");
    put(R"("subclassDefinition":{"name":"Champion"})",
        R"("subclassDefinition":{"name":"Champion","description":"<p>Crits.</p>"})");
    put(R"({"definition":{"name":"Fire Bolt","level":0})",
        R"({"definition":{"name":"Fire Bolt","level":0,"isHomebrew":true,"school":"Evocation","activation":{"activationTime":1,"activationType":1},)"
        R"("range":{"origin":"Ranged","rangeValue":120},"components":[1,2],"duration":{"durationType":"Instantaneous"},"description":"<p>Hot.</p>"})");
    put(R"("range":{"aoeSize":15},)", R"("range":{"aoeSize":15},"activation":{"activationType":3},)");
    const auto c = dnd::characterFromDdb(json);
    CHECK(c.has_value());
    if (!c) return;
    const auto item =
        std::find_if(c->items.begin(), c->items.end(), [](const auto& i) { return i.name == "Condenser"; });
    CHECK(item != c->items.end() && item->homebrew && item->tags == "Utility, Damage");
    CHECK(item->charges == 4 && item->chargesUsed == 3 && item->chargesReset == "dawn" &&
          item->chargesNote == "Regains 1d4 charges at dawn.");
    CHECK(c->details.lifestyle == "Comfortable");
    CHECK(c->settings.hpType == "rolled" && c->settings.encumbrance == "variant" && c->settings.coinWeight);
    CHECK(c->descriptions.size() == 2 && c->descriptions[0].first == "Half-Elf" &&
          c->descriptions[1] == std::make_pair(std::string("Champion"), std::string("Crits.")));
    const auto feature = [&c](const std::string& name) {
        const auto f =
            std::find_if(c->features.begin(), c->features.end(), [&](const auto& x) { return x.name == name; });
        return f == c->features.end() ? nullptr : &*f;
    };
    CHECK(feature("Water Whip") && feature("Water Whip")->source == "Second Wind" &&
          feature("Water Whip")->text == "A whip.");
    CHECK(feature("Fey Ancestry") && feature("Fey Ancestry")->text.find("**Chosen:** Wisdom") != std::string::npos);
    CHECK(feature("Second Wind") && feature("Second Wind")->text == "Heal.\n\n**At your level:** 1d10");
    CHECK(c->attacks.size() == 3 && c->attacks[2].notes == "Bonus action");
    const auto bolt =
        std::find_if(c->spells.begin(), c->spells.end(), [](const auto& s) { return s.name == "Fire Bolt"; });
    CHECK(bolt != c->spells.end() && bolt->text.find("*Evocation cantrip*") == 0 &&
          bolt->text.find("**Range:** 120 feet") != std::string::npos &&
          bolt->text.find("**Components:** V, S") != std::string::npos && bolt->text.find("Hot.") != std::string::npos);
    CHECK(c->spells[0].text.empty()); // Shield isn't homebrew: 5etools has it
    // Rests: a dawn roll stays by hand; a short-rest charge comes back.
    dnd::Character copy = *c;
    dnd::longRest(copy, true);
    CHECK(std::find_if(copy.items.begin(), copy.items.end(), [](const auto& i) {
              return i.name == "Condenser";
          })->chargesUsed == 3);
}

TEST(ddb_reimport_keeps_app_data) {
    auto fresh = dnd::characterFromDdb(kDdbCharacter);
    CHECK(fresh.has_value());
    dnd::Character current = *fresh;
    current.name = "Hero";
    current.file = "/c/Hero.json";
    current.playerToken = "secret";
    current.pcNote = "Hero";
    current.player = "Ana";
    current.portrait = "portraits/Hero.png";
    current.notes = "My notes";
    current.dmNotes = "Secret hook";
    current.diceColor = "#ff0000";
    current.abilities[0] = 3;
    current.hp = 1;
    current.slotsUsed[0] = 2;
    current.exhaustion = 2;
    current.effects.push_back({});
    current.companions.push_back({});
    current.customRolls.push_back({});

    const dnd::Character c = dnd::reimportedFromDdb(current, *fresh);
    // App-only data stays.
    CHECK(c.name == "Hero" && c.file == "/c/Hero.json" && c.playerToken == "secret" && c.pcNote == "Hero");
    CHECK(c.player == "Ana" && c.portrait == "portraits/Hero.png" && c.notes == "My notes");
    CHECK(c.dmNotes == "Secret hook" && c.diceColor == "#ff0000");
    CHECK(c.companions.size() == 1 && c.customRolls.size() == 1);
    // The sheet and play state come from D&D Beyond.
    CHECK(c.abilities[0] == fresh->abilities[0] && c.hp == fresh->hp && c.slotsUsed == fresh->slotsUsed);
    CHECK(c.exhaustion == 0 && c.effects.empty());
    CHECK(c.ddbId == "123456");

    // Empty app fields take the D&D Beyond values.
    current.player.clear();
    current.portrait.clear();
    current.notes.clear();
    const dnd::Character d = dnd::reimportedFromDdb(current, *fresh);
    CHECK(d.player == fresh->player && d.portrait == fresh->portrait && d.notes == fresh->notes);
}

TEST(ddb_html_to_text) {
    CHECK(dnd::ddbHtmlToText("<p>One &amp; two.</p>\r\n<p>Three</p>") == "One & two.\n\nThree" ||
          dnd::ddbHtmlToText("<p>One &amp; two.</p>\r\n<p>Three</p>") == "One & two.\nThree");
    CHECK(dnd::ddbHtmlToText("<ul><li>a</li><li>b</li></ul>") == "- a\n- b");
}

TEST(ddb_html_tables_become_markdown) {
    const std::string html =
        "<p>Your druid level determines the beasts.</p>\n<table>\n<caption>Beast Shapes</caption>\n<thead>\n<tr>\n"
        "<th>Level</th>\n<th>Max CR</th>\n<th>Limitations</th>\n</tr>\n</thead>\n<tbody>\n<tr>\n<td><p>2nd</p></td>\n"
        "<td>1/4</td>\n<td>No flying or swimming speed</td>\n</tr>\n<tr>\n<td>8th</td>\n<td>1</td>\n<td>&mdash;</td>\n"
        "</tr>\n</tbody>\n</table>\n<p>You can stay in a beast shape.</p>";
    const std::string text = dnd::ddbHtmlToText(html);
    CHECK(text.find("**Beast Shapes**") != std::string::npos);
    CHECK(
        text.find("| Level | Max CR | Limitations |\n| --- | --- | --- |\n| 2nd | 1/4 | No flying or swimming speed |\n"
                  "| 8th | 1 | \xe2\x80\x94 |") != std::string::npos);
    CHECK(text.find("You can stay in a beast shape.") != std::string::npos);
    CHECK(text.rfind("Your druid level determines the beasts.", 0) == 0);
}

// Action attacks (#366): a to-hit from the ability and proficiency; the modifier on the damage only when the
// text says so, and not on a bonus-action attack.
TEST(ddb_action_attacks_to_hit_and_damage) {
    std::string json = kDdbCharacter;
    const std::string actions = R"j("actions":{"class":[)j";
    const auto at = json.find(actions);
    CHECK(at != std::string::npos);
    const std::string blades =
        "<p>it deals psychic damage equal to 1d6 plus the ability modifier you used for the attack roll.</p>";
    json.insert(
        at + actions.size(),
        R"j({"name":"Psychic Blades: Attack (DEX)","abilityModifierStatId":2,"isProficient":true,"attackTypeRange":2,)j"
        R"j("dice":{"diceString":"1d6"},"damageTypeId":11,"activation":{"activationType":1},"description":")j" +
            blades +
            R"j("},{"name":"Psychic Blades: Bonus Attack (DEX)","abilityModifierStatId":2,"isProficient":true,)j"
            R"j("attackTypeRange":2,"dice":{"diceString":"1d4"},"damageTypeId":11,"activation":{"activationType":3},)j"
            R"j("description":")j" +
            blades +
            R"j("},{"name":"Lightning Launcher","abilityModifierStatId":4,"isProficient":true,"attackTypeRange":2,)j"
            R"j("dice":{"diceString":"1d6"},"damageTypeId":8,"activation":{"activationType":1},)j"
            R"j("description":"<p>it deals 1d6 lightning damage on a hit.</p>"},)j");
    const auto c = dnd::characterFromDdb(json);
    CHECK(c.has_value());
    if (!c) return;
    const auto find = [&](const std::string& name) {
        for (const auto& a : c->attacks)
            if (a.name == name) return a;
        return dnd::CharacterAttack{};
    };
    const auto sign = [](int v) { return (v >= 0 ? "+" : "") + std::to_string(v); };
    const int dex = dnd::abilityModifier(c->abilities[1]), intel = dnd::abilityModifier(c->abilities[3]);
    const auto main = find("Psychic Blades: Attack (DEX)"), bonus = find("Psychic Blades: Bonus Attack (DEX)"),
               launcher = find("Lightning Launcher");
    CHECK(main.toHit == sign(dex + 3) && main.damage == "1d6" + (dex ? sign(dex) : "") + " psychic");
    CHECK(bonus.toHit == sign(dex + 3) && bonus.damage == "1d4 psychic");
    CHECK(launcher.toHit == sign(intel + 3) && launcher.damage == "1d6 lightning");
}

TEST(ddb_ki_features_without_dice) {
    // Water Whip's damage is in its words, "your Martial Arts die + your ... modifier", with D&D Beyond's dice empty;
    // Fist of Unbroken Air has none (#489).
    std::string json = kDdbCharacter;
    json.replace(json.find(R"("name":"Fighter")"), 16, R"("name":"Monk")");
    const std::string actions = R"j("actions":{"class":[)j";
    json.insert(
        json.find(actions) + actions.size(),
        R"j({"name":"Water Whip","saveStatId":2,"damageTypeId":1,"activation":{"activationType":3},"description":)j"
        R"j("<p>The creature takes bludgeoning damage equal to your Martial Arts die + your Dexterity modifier, plus )j"
        R"j(an extra 1d10 bludgeoning damage for each additional ki point you spend.</p>"},)j"
        R"j({"name":"Fist of Unbroken Air","saveStatId":1,"damageTypeId":1,"description":"<p>Pushed 10 feet.</p>"},)j");
    const auto c = dnd::characterFromDdb(json);
    CHECK(c.has_value());
    if (!c) return;
    const auto find = [&](const std::string& name) {
        for (const auto& a : c->attacks)
            if (a.name == name) return a;
        return dnd::CharacterAttack{};
    };
    const auto whip = find("Water Whip"), fist = find("Fist of Unbroken Air");
    CHECK(whip.damage == "1d4+2 bludgeoning");
    CHECK(whip.notes == "Bonus action; +1d10 per extra ki point");
    CHECK(fist.toHit.rfind("DC ", 0) == 0 && fist.damage.empty());
}

TEST(ddb_actions_versatile_and_snippets) {
    // Every action is imported with snippet values filled in; displayAsAttack rows without dice are kept;
    // versatile weapons record two-handed damage; lineage spells keep their own ability and uses (#492).
    std::string json = kDdbCharacter;
    // Replace Fighter 3 with Monk 5 (Martial Arts 1d6, +3 prof) and give the subclass a casting ability.
    json.replace(json.find(R"("id":1,"level":3)"), 16, R"("id":1,"level":5)");
    json.replace(json.find(R"("name":"Fighter")"), 16, R"("name":"Monk")");
    json.replace(json.find(R"("subclassDefinition":{"name":"Champion"})"), 40,
                 R"("subclassDefinition":{"name":"Four Elements","spellCastingAbilityId":5})");
    json.replace(
        json.find(R"("classFeatures":[)"), 17,
        R"("classFeatures":[{"definition":{"id":500,"name":"Martial Arts"},"levelScale":{"dice":{"diceString":"1d6"}}},)");
    // Give the Longsword Versatile notes ("1d10") and Martial Arts simple-weapon Quarterstaff-style behavior.
    const std::string vKey = R"("properties":[{"name":"Versatile"}])";
    const auto vPos = json.find(vKey);
    CHECK(vPos != std::string::npos);
    if (vPos == std::string::npos) return;
    json.replace(vPos, vKey.size(), R"("properties":[{"name":"Versatile","notes":"1d10"}])");
    // Give the race spell Dancing Lights its own CHA ability and 1/long rest use.
    const std::string raceSpell = R"("race":[{"definition":{"name":"Dancing Lights","level":0}}])";
    const auto rPos = json.find(raceSpell);
    CHECK(rPos != std::string::npos);
    if (rPos == std::string::npos) return;
    json.replace(
        rPos, raceSpell.size(),
        R"("race":[{"definition":{"name":"Dancing Lights","level":0},"spellCastingAbilityId":6,"limitedUse":{"maxUses":1,"numberUsed":0,"resetType":2}}])");
    // Add Patient Defense (no dice), Ki Points (activation 8 -> Other), and Unarmed Strike (Dex.) bonus attack.
    const std::string actions = R"j("actions":{"class":[)j";
    json.insert(
        json.find(actions) + actions.size(),
        R"j({"name":"Patient Defense","componentId":500,"activation":{"activationType":3},"snippet":"Spend 1 ki to Dodge ({{scalevalue}}, DC {{savedc:wis}})."},)j"
        R"j({"name":"Ki Points","componentId":500,"activation":{"activationType":8},"limitedUse":{"maxUses":5,"numberUsed":1,"resetType":1},"snippet":"You have {{limiteduse}} points and DC {{savedc:wis}} (half {{classlevel*5#unsigned}}, {{(modifier:dex+classlevel)#signed}})."},)j"
        R"j({"name":"Channel Divinity","saveStatId":5,"displayAsAttack":null,"activation":{"activationType":8},"snippet":"Channel divine energy."},)j"
        R"j({"name":"Unarmed Strike (Dex.)","displayAsAttack":true,"isMartialArts":true,"isProficient":true,"attackTypeRange":1,"damageTypeId":1,"activation":{"activationType":3},"snippet":"Strike unarmed."},)j");
    const auto c = dnd::characterFromDdb(json);
    CHECK(c.has_value());
    if (!c) return;
    const auto findAtk = [&](const std::string& name) {
        for (const auto& a : c->attacks)
            if (a.name == name) return a;
        return dnd::CharacterAttack{};
    };
    const auto findAct = [&](const std::string& name) {
        for (const auto& a : c->actions)
            if (a.name == name) return a;
        return dnd::CharacterAction{};
    };
    // Versatile two-handed damage on Longsword (+2 STR + 1 magic = +3).
    CHECK(findAtk("Longsword").versatile == "1d10+3 slashing");
    // Unarmed Strike (Dex.) imported as a bonus-action Martial Arts attack (DEX +2, prof +3 = +5; 1d6+2).
    const auto unarmedBonus = findAtk("Unarmed Strike (Dex.)");
    CHECK(unarmedBonus.toHit == "+5" && unarmedBonus.damage == "1d6+2 bludgeoning" &&
          dnd::attackActivation(unarmedBonus) == 2);
    // Patient Defense (Bonus action = 2) and Ki Points (Other = 0) with snippets filled in.
    const auto pd = findAct("Patient Defense"), ki = findAct("Ki Points");
    CHECK(pd.activation == 2 && pd.text.find("1d6, DC 11") != std::string::npos);
    CHECK(ki.activation == 0 && ki.text.find("5 points and DC 11 (half 25, +7)") != std::string::npos);
    // A save D&D Beyond doesn't show as an attack (Channel Divinity): listed under Other, no attack row.
    CHECK(findAct("Channel Divinity").activation == 0 && findAtk("Channel Divinity").name.empty());
    // Lineage spell keeps its own ability and limited use.
    bool foundLights = false;
    for (const auto& sp : c->spells)
        if (sp.name == "Dancing Lights") {
            foundLights = true;
            CHECK(sp.ability == "cha" && sp.uses == 1 && !sp.shortRest);
        }
    CHECK(foundLights);
}
