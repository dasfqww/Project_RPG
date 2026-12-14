"""Author the optional licensed Bow shot and connect the weapon's GAS/input data.

Stages: clips, montage, animation, equipment, jump_input, verify. Authoring is allowed only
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

ROOT = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/Bow/"
SOURCE = "Attack_A/AS_Bow_Attack_A_1_All"
DEST = "/Game/LocalRPGAnimations/Bow/Attack"
SEQ = DEST + "/A_BowBasicShot"
MONTAGE = DEST + "/AM_BowBasicShot"
SHARED_MONTAGE = "/Game/Blueprints/Character/Player/Anim/Montage/AM_Player_HitReaction"
INPUT_ROOT = "/Game/Blueprints/Character/Player/Input"
ACTOR = "/Game/Blueprints/Weapon/BP_PlayerBow"
BOW_LAYER = "/Game/Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_Bow"
CONTEXT = INPUT_ROOT + "/IMC_Bow"
JUMP_ACTION = INPUT_ROOT + "/IA_BowJump"
ACTION = INPUT_ROOT + "/Actions/IA_LightAttack_Weapon"
LOCK_ABILITY = "/Game/Blueprints/Character/Player/Abilities/GA_Player_TargetLock.GA_Player_TargetLock_C"
SHARED_ACTIONS = (ACTION, INPUT_ROOT + "/Actions/IA_IdentitySkill", INPUT_ROOT + "/Actions/IA_TargetLock")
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


def weapon_mappings():
    actions = {load(path) for path in SHARED_ACTIONS}
    reference = [m for m in mappings(load(INPUT_ROOT + "/IMC_GreatSword")) if prop(m, "action") in actions]
    require({prop(m, "action") for m in reference} == actions, "Shared weapon bindings are incomplete")
    # Object references in these rows are shared input actions, not instanced triggers owned by the source IMC.
    require(all(not prop(m, "modifiers") and not prop(m, "triggers")
                and not prop(m, "player_mappable_key_settings") for m in reference), "Unexpected instanced binding settings")
    jump = load(JUMP_ACTION)
    require(prop(jump, "value_type") == ue.InputActionValueType.BOOLEAN and not prop(jump, "triggers")
            and not prop(jump, "modifiers"), "Expected a digital jump action")
    jump_rows = []
    keys = ("LeftAlt", "Gamepad_FaceButton_Bottom")
    for key_name in keys:
        key = ue.Key()
        require(key.import_text(key_name), "Unknown jump key: " + key_name)
        row = ue.EnhancedActionKeyMapping()
        row.set_editor_property("action", jump)
        row.set_editor_property("key", key)
        jump_rows.append(row)
    for name in ("IMC_Default", "IMC_TargetLock"):
        require(not any(prop(m, "key").export_text() in keys for m in mappings(load(INPUT_ROOT + "/" + name))),
                "Bow jump conflicts with " + name)
    return reference + jump_rows


def ensure_jump_action():
    if not ASSETS.does_asset_exist(JUMP_ACTION):
        guard(JUMP_ACTION)
        folder, name = JUMP_ACTION.rsplit("/", 1)
        factory = ue.InputAction_Factory()
        factory.set_editor_property("input_action_class", ue.InputAction)
        jump = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.InputAction, factory)
        require(jump is not None, "Could not create Bow jump input")
        save(jump)


def bind_jump_input():
    guard(CONTEXT)
    ensure_jump_action()
    context = load(CONTEXT)
    rows = weapon_mappings()
    existing = sorted(m.export_text() for m in mappings(context))
    if existing == sorted(m.export_text() for m in rows):
        return verify_equipment()
    shared = {load(p) for p in SHARED_ACTIONS}
    require(existing == sorted(m.export_text() for m in rows if prop(m, "action") in shared),
            "Apply the verified Bow attack, identity and target-lock bindings first")
    group = prop(context, "default_key_mappings")
    group.set_editor_property("mappings", rows)
    context.set_editor_property("default_key_mappings", group)
    save(context)
    return verify_equipment()


def author_equipment():
    guard(ACTOR, CONTEXT)
    ensure_jump_action()

    ability = ue.load_class(None, ABILITY)
    require(ability is not None, "Build the native Bow ability first")
    bp = load(ACTOR)
    cdo = ue.get_default_object(bp.generated_class())
    data = prop(cdo, "player_weapon_data")
    require(prop(data, "weapon_anim_layer_to_link") == load(BOW_LAYER).generated_class(),
            "Preserve the existing independent Bow Linked AnimLayer")
    require(not prop(data, "special_weapon_abilities"), "Preserve existing weapon grants")
    reference = weapon_mappings()
    if ASSETS.does_asset_exist(CONTEXT):
        context = load(CONTEXT)
        expected = {m.export_text() for m in reference}
        require(all(m.export_text() in expected for m in mappings(context)), "Preserve unrecognized Bow context")
    else:
        context = ASSETS.duplicate_asset(INPUT_ROOT + "/IMC_GreatSword", CONTEXT)
        context.set_editor_property("mapping_profile_overrides", {})
    group = prop(context, "default_key_mappings")
    group.set_editor_property("mappings", reference)
    context.set_editor_property("default_key_mappings", group)
    save(context)
    entry = ue.RPGPlayerAbilitySet()
    # EditDefaultsOnly members on detached structs are not writable through
    # set_editor_property. Import the full native defaults struct instead.
    require(entry.import_text('(InputTag=(TagName="InputTag.LightAttack.GreatSword"),'
                              'AbilityToGrant="/Script/Project_RPG.RPGBowBasicShotAbility")'),
            "Could not initialize the Bow grant struct")
    require(prop(entry, "ability_to_grant") == ability, "Wrong imported ability class")
    existing = list(prop(data, "default_weapon_abilities"))
    require(all(prop(e, "ability_to_grant") and prop(e, "ability_to_grant").get_path_name() in (ABILITY, LOCK_ABILITY)
                for e in existing), "Preserve unrecognized Bow ability")
    sword = ue.get_default_object(load("/Game/Blueprints/Weapon/BP_PlayerWeapon").generated_class())
    lock = [e for e in prop(prop(sword, "player_weapon_data"), "default_weapon_abilities")
            if prop(e, "ability_to_grant") and prop(e, "ability_to_grant").get_path_name() == LOCK_ABILITY]
    require(len(lock) == 1, "Expected the existing target-lock weapon grant")
    data.set_editor_property("default_weapon_abilities", [entry, lock[0]])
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
    require(len(entries) == 2 and not prop(data, "special_weapon_abilities")
            and prop(entries[0], "ability_to_grant").get_path_name() == ABILITY
            and prop(entries[0], "input_tag").export_text() == make_tag("InputTag.LightAttack.GreatSword").export_text()
            and prop(entries[1], "ability_to_grant").get_path_name() == LOCK_ABILITY
            and prop(entries[1], "input_tag").export_text() == make_tag("InputTag.Toggleable.TargetLock").export_text()
            and prop(data, "weapon_input_mapping_context") == context, "Incorrect Bow weapon grants")
    require(sorted(m.export_text() for m in mappings(context)) == sorted(m.export_text() for m in weapon_mappings()),
            "Bow weapon bindings differ from the shared attack, identity, lock and jump actions")
    require(abs(prop(prop(data, "weapon_base_damage"), "value")-BASE_DAMAGE) < .001, "Wrong Bow base scalar")
    return {"actor": ACTOR, "ability": ABILITY, "input": CONTEXT,
            "bindings": [{"action": prop(m, "action").get_name(), "key": prop(m, "key").export_text()}
                         for m in mappings(context)], "base_damage": BASE_DAMAGE}


def main():
    stage = os.environ.get("RPG_BOW_SHOT_STAGE", "verify")
    require(stage in {"clips", "montage", "animation", "equipment", "jump_input", "verify"}, "Unknown stage")
    if stage in {"clips", "animation"}:
        author_clip()
    if stage in {"montage", "animation"}:
        result = {"animation": author_montage()}
    elif stage == "clips":
        result = {"sequence": verify_clip().get_path_name()}
    elif stage == "jump_input":
        result = {"equipment": bind_jump_input()}
    elif stage == "equipment":
        result = {"equipment": author_equipment()}
    else:
        result = {"animation": verify_animation(), "equipment": verify_equipment()}
    if os.environ.get("RPG_BOW_PROOF"):
        Path(os.environ["RPG_BOW_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_BASIC_SHOT_COMPLETE " + stage)


if __name__ == "__main__":
    main()
