"""Author the optional licensed Bow shot and connect the weapon's GAS/input data.

Stages: clips, montage, animation, equipment, verify. Authoring is allowed only
in an expressly named physical private project. Original pack, universal ABP,
sword and shared input assets are read-only; the local animation is not published.
"""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (ASSETS, PLAYER_SKELETON, load, prop,
    require, retarget_sequences, save)

ROOT = "/Game/RPG_Animations_Pack/Anims/Bow/"
SOURCE = "Attack_A/AS_Bow_Attack_A_1_All"
DEST = "/Game/LocalRPGAnimations/Bow/Attack"
SEQ = DEST + "/A_BowBasicShot"
MONTAGE = DEST + "/AM_BowBasicShot"
SHARED_MONTAGE = "/Game/Blueprints/Character/Player/Anim/Montage/AM_Player_HitReaction"
INPUT_ROOT = "/Game/Blueprints/Character/Player/Input"
ACTOR = "/Game/Blueprints/Weapon/BP_PlayerBow"
BOW_LAYER = "/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_Bow"
CONTEXT = INPUT_ROOT + "/IMC_Bow"
ACTION = INPUT_ROOT + "/Actions/IA_LightAttack_Weapon"
ABILITY = "/Script/Project_RPG.RPGBowBasicShotAbility"
# Sampled the authored pose timeline: transition to the release/follow-through
# occurs between 1.167 and 1.283 seconds. This is an animation cue, not physics.
RELEASE_TIME = 1.22
RELEASE_NAME = "BowShotRelease"
BASE_DAMAGE = 20.0  # provisional in-game GAS balance scalar, not a physical value


def guard(*paths):
    raw = os.environ.get("RPG_BOW_PRIVATE_ROOT")
    require(raw, "Authoring requires an explicit private project")
    root = Path(raw).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong private project")
    for path in paths:
        out = root / "Content" / (path.removeprefix("/Game/") + ".uasset")
        require(out.resolve() == out.absolute(), "Refusing linked output: " + path)


def slot_name():
    name = prop(prop(load(SHARED_MONTAGE), "slot_anim_tracks")[0], "slot_name")
    require(str(name) == "UpperBodySlot", "Existing shared upper-body slot contract changed")
    return name


def verify_clip():
    sequence, source = load(SEQ), load(ROOT + SOURCE)
    require(prop(sequence, "skeleton") == load(PLAYER_SKELETON)
            and not prop(sequence, "enable_root_motion") and prop(sequence, "force_root_lock"),
            "Wrong shot skeleton/root policy")
    require(abs(sequence.get_play_length() - source.get_play_length()) < .05
            and not ue.AnimationLibrary.get_animation_notify_events(sequence), "Wrong shot sequence")
    return sequence


def author_clip():
    guard(SEQ)
    require(not ASSETS.does_asset_exist(SEQ), "Preserve existing shot sequence")
    sequence = retarget_sequences({"A_BowBasicShot": SOURCE}, DEST, source_root=ROOT)["A_BowBasicShot"]
    save(sequence)
    return verify_clip()


def author_montage():
    guard(MONTAGE)
    require(not ASSETS.does_asset_exist(MONTAGE), "Preserve existing shot montage")
    sequence = verify_clip()
    factory = ue.AnimMontageFactory()
    factory.set_editor_property("source_animation", sequence)
    factory.set_editor_property("target_skeleton", prop(sequence, "skeleton"))
    folder, name = MONTAGE.rsplit("/", 1)
    montage = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.AnimMontage, factory)
    require(montage is not None, "Could not create shot Montage")
    tracks = list(prop(montage, "slot_anim_tracks"))
    require(len(tracks) == 1, "Expected a single shot track")
    tracks[0].set_editor_property("slot_name", slot_name())
    montage.set_editor_property("slot_anim_tracks", tracks)
    ue.AnimationLibrary.add_animation_notify_track(montage, "Release")
    notify = ue.AnimationLibrary.add_animation_notify_event(montage, "Release", RELEASE_TIME,
                                                           ue.AnimNotify_PlayMontageNotify)
    require(notify is not None, "Missing release notify")
    notify.set_editor_property("notify_name", RELEASE_NAME)
    save(montage)
    return verify_animation()


def verify_animation():
    sequence = verify_clip()
    montage = load(MONTAGE)
    tracks = prop(montage, "slot_anim_tracks")
    events = ue.AnimationLibrary.get_animation_notify_events(montage)
    require(prop(montage, "skeleton") == prop(sequence, "skeleton") and len(tracks) == 1
            and prop(tracks[0], "slot_name") == slot_name(), "Wrong montage skeleton/slot")
    require(len(events) == 1, "Expected a single release notify")
    notify = prop(events[0], "notify")
    trigger = ue.AnimationLibrary.get_anim_notify_event_trigger_time(events[0])
    require(isinstance(notify, ue.AnimNotify_PlayMontageNotify)
            and str(prop(notify, "notify_name")) == RELEASE_NAME and abs(trigger-RELEASE_TIME) < .02,
            "Wrong shot release")
    require(abs(montage.get_play_length() - sequence.get_play_length()) < .05, "Wrong Montage duration")
    return {"sequence": SEQ, "source": ROOT + SOURCE, "montage": MONTAGE,
            "length": montage.get_play_length(), "slot": str(slot_name()), "release": trigger}


def make_tag(name):
    value = ue.GameplayTag()
    require(value.import_text(f'(TagName="{name}")'), "Missing input tag: " + name)
    return value


def mappings(context):
    return prop(prop(context, "default_key_mappings"), "mappings")


def light_action_mapping(context):
    action = load(ACTION)
    return [m for m in mappings(context) if prop(m, "action") == action]


def author_equipment():
    guard(ACTOR, CONTEXT)

    ability = ue.load_class(None, ABILITY)
    require(ability is not None, "Build the native Bow ability first")
    bp = load(ACTOR)
    cdo = ue.get_default_object(bp.generated_class())
    data = prop(cdo, "player_weapon_data")
    require(prop(data, "weapon_anim_layer_to_link") == load(BOW_LAYER).generated_class(),
            "Preserve the existing independent Bow Linked AnimLayer")
    require(not prop(data, "default_weapon_abilities") and not prop(data, "special_weapon_abilities")
            and prop(data, "weapon_input_mapping_context") is None, "Preserve existing weapon grants")
    # Preserve the existing remappable light-attack action/key contract. The
    # common configuration's historical tag names the sword; the grant is Bow-only.
    original = load(INPUT_ROOT + "/IMC_GreatSword")
    # Resume after an interrupted first authoring run only if the private
    # context is already exactly the intended independent mapping.
    if ASSETS.does_asset_exist(CONTEXT):
        context = load(CONTEXT)
        require(len(mappings(context)) == len(light_action_mapping(context))
                and len(mappings(context)) > 0, "Preserve unrecognized Bow context")
    else:
        context = ASSETS.duplicate_asset(original.get_path_name().split(".")[0], CONTEXT)
        require(context is not None and light_action_mapping(context), "Light attack mapping missing")
        for action in set(prop(m, "action") for m in mappings(context) if prop(m, "action") != load(ACTION)):
            context.unmap_all_keys_from_action(action)
        context.set_editor_property("mapping_profile_overrides", {})
        save(context)
    entry = ue.RPGPlayerAbilitySet()
    # EditDefaultsOnly members on detached structs are not writable through
    # set_editor_property. Import the full native defaults struct instead.
    require(entry.import_text('(InputTag=(TagName="InputTag.LightAttack.GreatSword"),'
                              'AbilityToGrant="/Script/Project_RPG.RPGBowBasicShotAbility")'),
            "Could not initialize the Bow grant struct")
    require(prop(entry, "ability_to_grant") == ability, "Wrong imported ability class")
    data.set_editor_property("default_weapon_abilities", [entry])
    data.set_editor_property("weapon_input_mapping_context", context)
    damage = prop(data, "weapon_base_damage")
    damage.set_editor_property("value", BASE_DAMAGE)
    data.set_editor_property("weapon_base_damage", damage)
    cdo.set_editor_property("player_weapon_data", data)
    save(bp)
    return verify_equipment()


def verify_equipment():
    bp = load(ACTOR)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    require(prop(bp, "status") == ue.BlueprintStatus.BS_UP_TO_DATE, "Bow compile failed")
    cdo = ue.get_default_object(bp.generated_class())
    data = prop(cdo, "player_weapon_data")
    require(prop(data, "weapon_anim_layer_to_link") == load(BOW_LAYER).generated_class(),
            "Preserve the existing independent Bow Linked AnimLayer")
    context = load(CONTEXT)
    entries = prop(data, "default_weapon_abilities")
    require(len(entries) == 1 and not prop(data, "special_weapon_abilities")
            and prop(entries[0], "ability_to_grant").get_path_name() == ABILITY
            and prop(entries[0], "input_tag").export_text() == make_tag("InputTag.LightAttack.GreatSword").export_text()
            and prop(data, "weapon_input_mapping_context") == context,
            "Wrong Bow-only basic attack grant")
    require(len(mappings(context)) > 0 and len(mappings(context)) == len(light_action_mapping(context)),
            "Bow context must map light attack only")
    require(abs(prop(prop(data, "weapon_base_damage"), "value")-BASE_DAMAGE) < .001, "Wrong Bow base scalar")
    return {"actor": ACTOR, "ability": ABILITY, "input": CONTEXT,
            "keys": [str(prop(m, "key")) for m in mappings(context)], "base_damage": BASE_DAMAGE}


def main():
    stage = os.environ.get("RPG_BOW_SHOT_STAGE", "verify")
    require(stage in {"clips", "montage", "animation", "equipment", "verify"}, "Unknown stage")
    if stage in {"clips", "animation"}:
        author_clip()
    if stage in {"montage", "animation"}:
        result = {"animation": author_montage()}
    elif stage == "clips":
        result = {"sequence": verify_clip().get_path_name()}
    elif stage == "equipment":
        result = {"equipment": author_equipment()}
    else:
        result = {"animation": verify_animation(), "equipment": verify_equipment()}
    if os.environ.get("RPG_BOW_PROOF"):
        Path(os.environ["RPG_BOW_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_BASIC_SHOT_COMPLETE " + stage)


if __name__ == "__main__":
    main()
