"""Author the knight's equipment grants and Enhanced Input mappings on a private copy."""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureBowBasicShot import ACTION, INPUT_ROOT, LOCK_ABILITY, JUMP_ACTION, make_tag, mappings, weapon_mappings
from ConfigureCommonLocomotionPack import ASSETS, load, prop, require, save
from ConfigureSpearShieldEquipment import ACTOR, LAYER, grip_errors, guard, create

CONTEXT = INPUT_ROOT + "/IMC_SpearShield"
CONFIG = INPUT_ROOT + "/DA_InputConfig"
SKILLS = {"Guard": "RightMouseButton", "Counter": "X", "Advance": "LeftShift",
          "Flurry": "MiddleMouseButton", "Barrier": "Z"}
TAGS = {"Thrust": "InputTag.LightAttack.GreatSword", "Lock": "InputTag.Toggleable.TargetLock",
        **{k: "InputTag." + ("MustBeHeld." if k == "Guard" else "") + "Spear" + k for k in SKILLS}}
ABILITIES = {k: LOCK_ABILITY if k == "Lock" else "/Script/Project_RPG.RPGSpear" + k + "Ability" for k in TAGS}
ACTIONS = {k: INPUT_ROOT + "/IA_Spear" + k for k in SKILLS}


def public_rows():
    shared = {load(ACTION), load(INPUT_ROOT + "/Actions/IA_TargetLock"), load(JUMP_ACTION)}
    rows = [m for m in weapon_mappings() if prop(m, "action") in shared]
    used = {prop(row, "key").export_text() for row in rows}
    for context in ("IMC_Default", "IMC_TargetLock"):
        used.update(prop(row, "key").export_text() for row in mappings(load(INPUT_ROOT + "/" + context)))
    for k, name in SKILLS.items():
        key = ue.Key()
        require(key.import_text(name) and key.export_text() not in used, "Conflicting key: " + name)
        used.add(name)
        row = ue.EnhancedActionKeyMapping()
        row.set_editor_property("action", load(ACTIONS[k]))
        row.set_editor_property("key", key)
        rows.append(row)
    return rows


def grant(k):
    entry = ue.RPGPlayerAbilitySet()
    ability = ue.load_class(None, ABILITIES[k])
    require(ability and entry.import_text(f'(InputTag=(TagName="{TAGS[k]}"),AbilityToGrant="{ABILITIES[k]}")')
            and prop(entry, "ability_to_grant") == ability, "Invalid ability grant " + k)
    return entry


def bind():
    root = guard(*ACTIONS.values())
    for path in (ACTOR, CONTEXT, CONFIG):
        file = root / "Content" / (path.removeprefix("/Game/") + ".uasset")
        require(file.resolve() == file, "Expected physical output: " + path)
    bp, context, config = load(ACTOR), load(CONTEXT), load(CONFIG)
    actor = ue.get_default_object(bp.generated_class())
    data = prop(actor, "player_weapon_data")
    require(prop(data, "weapon_anim_layer_to_link") == load(LAYER).generated_class(), "Expected knight equipment")
    require(all(prop(g, "ability_to_grant").get_path_name() == ABILITIES["Thrust"]
                for g in prop(data, "default_weapon_abilities")), "Preserve other weapon abilities")
    require(all(prop(m, "action") == load(ACTION) for m in mappings(context)), "Preserve other knight bindings")
    require(prop(data, "weapon_input_mapping_context") == context, "Expected the stage 3 context")
    grants = [grant(k) for k in TAGS]
    entries = list(prop(config, "ability_input_actions"))
    for k, path in ACTIONS.items():
        tag = make_tag(TAGS[k])
        require(all(prop(e, "input_tag") != tag for e in entries), "Preserve other action bindings")
        factory = ue.InputAction_Factory()
        factory.set_editor_property("input_action_class", ue.InputAction)
        action = create(path, ue.InputAction, factory)
        save(action)
        entry = ue.WarriorInputActionConfig()
        require(entry.import_text(f'(InputTag=(TagName="{TAGS[k]}"),InputAction="{action.get_path_name()}",'
                                  'bShowInInputOptionMenu=False)'), "Could not register action " + k)
        entries.append(entry)
    config.set_editor_property("ability_input_actions", entries)
    save(config)
    group = prop(context, "default_key_mappings")
    group.set_editor_property("mappings", public_rows())
    context.set_editor_property("default_key_mappings", group)
    save(context)
    data.set_editor_property("default_weapon_abilities", grants)
    actor.set_editor_property("player_weapon_data", data)
    save(bp)


def verify():
    bp = load(ACTOR)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    require(prop(bp, "status") == ue.BlueprintStatus.BS_UP_TO_DATE, "Knight weapon compile")
    actor = ue.get_default_object(bp.generated_class())
    data = prop(actor, "player_weapon_data")
    grants = list(prop(data, "default_weapon_abilities"))
    context = load(CONTEXT)
    require(prop(data, "weapon_input_mapping_context") == context and len(grants) == len(TAGS)
            and prop(data, "weapon_anim_layer_to_link") == load(LAYER).generated_class()
            and abs(prop(prop(data, "weapon_base_damage"), "value") - 20.) < .001, "Knight weapon defaults")
    for k, entry in zip(TAGS, grants):
        require(prop(entry, "ability_to_grant").get_path_name() == ABILITIES[k]
                and prop(entry, "input_tag").export_text() == make_tag(TAGS[k]).export_text(), "Wrong grant " + k)
    entries = prop(load(CONFIG), "ability_input_actions")
    for k, path in ACTIONS.items():
        entry, = [e for e in entries if prop(e, "input_tag").export_text() == make_tag(TAGS[k]).export_text()]
        require(prop(entry, "input_action") == load(path), "Wrong input action " + k)
    rows = mappings(context)
    require(sorted(row.export_text() for row in rows) == sorted(row.export_text() for row in public_rows()),
            "Knight bindings changed")
    clip = "/Game/LocalRPGAnimations/SpearShield/Attack/A_SpearShieldBasicThrust"
    contact = grip_errors(actor, load(clip)) if ASSETS.does_asset_exist(clip) else {}
    require(all(cm < 4. for cm in contact.values()), "Thrust hand contact")
    return dict(actor=ACTOR, grants=ABILITIES, keys=SKILLS, context=CONTEXT, max_contact_error_cm=contact)


if __name__ == "__main__":
    if os.environ.get("RPG_KNIGHT_STAGE") == "bind_combat":
        bind()
    report = verify()
    if os.environ.get("RPG_KNIGHT_PROOF"):
        Path(os.environ["RPG_KNIGHT_PROOF"]).write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("RPG_KNIGHT_THRUST_INPUT_COMPLETE")
