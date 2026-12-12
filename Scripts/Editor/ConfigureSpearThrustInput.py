"""Bind the knight's light thrust to the shared attack action on a physical project copy."""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureBowBasicShot import ACTION, INPUT_ROOT, make_tag, mappings
from ConfigureCommonLocomotionPack import ASSETS, load, prop, require, save
from ConfigureSpearShieldEquipment import ACTOR, LAYER, grip_errors, guard

CONTEXT = INPUT_ROOT + "/IMC_SpearShield"
ABILITY = "/Script/Project_RPG.RPGSpearThrustAbility"
INPUT_TAG = "InputTag.LightAttack.GreatSword"


def attack_rows():
    action = load(ACTION)
    rows = [row for row in mappings(load(INPUT_ROOT + "/IMC_GreatSword")) if prop(row, "action") == action]
    require(rows and all(not prop(row, "modifiers") and not prop(row, "triggers")
                         and not prop(row, "player_mappable_key_settings") for row in rows), "Shared light attack bindings")
    return rows


def bind():
    root = guard()
    for path in (ACTOR, CONTEXT):
        file = root / "Content" / (path.removeprefix("/Game/") + ".uasset")
        require(file.resolve() == file, "Expected physical output: " + path)
    bp = load(ACTOR)
    actor = ue.get_default_object(bp.generated_class())
    data = prop(actor, "player_weapon_data")
    require(prop(data, "weapon_anim_layer_to_link") == load(LAYER).generated_class(), "Expected knight equipment")
    ability = ue.load_class(None, ABILITY)
    require(ability, "Build the native spear thrust first")
    grants = prop(data, "default_weapon_abilities")
    require(not grants or (len(grants) == 1 and prop(grants[0], "ability_to_grant") == ability),
            "Preserve other weapon abilities")
    rows = attack_rows()
    if ASSETS.does_asset_exist(CONTEXT):
        context = load(CONTEXT)
        require(all(prop(row, "action") == load(ACTION) for row in mappings(context)), "Preserve other knight bindings")
    else:
        context = ASSETS.duplicate_asset(INPUT_ROOT + "/IMC_GreatSword", CONTEXT)
        require(context, "Could not create knight input context")
    mapped = prop(data, "weapon_input_mapping_context")
    require(not mapped or mapped == context, "Preserve existing weapon context")
    group = prop(context, "default_key_mappings")
    group.set_editor_property("mappings", rows)
    context.set_editor_property("default_key_mappings", group)
    context.set_editor_property("mapping_profile_overrides", {})
    save(context)
    entry = ue.RPGPlayerAbilitySet()
    require(entry.import_text(f'(InputTag=(TagName="{INPUT_TAG}"),AbilityToGrant="{ABILITY}")')
            and prop(entry, "ability_to_grant") == ability, "Could not construct thrust ability grant")
    data.set_editor_property("default_weapon_abilities", [entry])
    data.set_editor_property("weapon_input_mapping_context", context)
    damage = prop(data, "weapon_base_damage")
    damage.set_editor_property("value", 20.)
    data.set_editor_property("weapon_base_damage", damage)
    actor.set_editor_property("player_weapon_data", data)
    save(bp)


def verify():
    bp = load(ACTOR)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    require(prop(bp, "status") == ue.BlueprintStatus.BS_UP_TO_DATE, "Knight weapon compile")
    actor = ue.get_default_object(bp.generated_class())
    data = prop(actor, "player_weapon_data")
    grant, = prop(data, "default_weapon_abilities")
    context = load(CONTEXT)
    require(prop(data, "weapon_input_mapping_context") == context and prop(grant, "ability_to_grant").get_path_name() == ABILITY
            and prop(grant, "input_tag").export_text() == make_tag(INPUT_TAG).export_text()
            and prop(data, "weapon_anim_layer_to_link") == load(LAYER).generated_class()
            and abs(prop(prop(data, "weapon_base_damage"), "value") - 20.) < .001, "Thrust weapon defaults")
    rows = mappings(context)
    require(sorted(row.export_text() for row in rows) == sorted(row.export_text() for row in attack_rows()),
            "Knight must expose the shared light attack action bindings")
    clip = "/Game/LocalRPGAnimations/SpearShield/Attack/A_SpearShieldBasicThrust"
    contact = grip_errors(actor, load(clip)) if ASSETS.does_asset_exist(clip) else {}
    require(all(cm < 4. for cm in contact.values()), "Thrust hand contact")
    return dict(actor=ACTOR, ability=ABILITY, input_tag=INPUT_TAG, keys=[prop(r, "key").export_text() for r in rows],
                context=CONTEXT, base_damage=20, max_contact_error_cm=contact)


if __name__ == "__main__":
    if os.environ.get("RPG_KNIGHT_STAGE") == "bind_attack":
        bind()
    report = verify()
    if os.environ.get("RPG_KNIGHT_PROOF"):
        Path(os.environ["RPG_KNIGHT_PROOF"]).write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("RPG_KNIGHT_THRUST_INPUT_COMPLETE")
