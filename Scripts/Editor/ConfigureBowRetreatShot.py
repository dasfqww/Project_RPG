"""Author the optional Bow retreat skill and explicit development class profile.

Only writes new physical packages inside a private project. The owned licensed
motion and the derived local graph remain excluded from Git. No sword, common
ABP, shared class/skill table, equipment, or input assets are edited.
"""
import json
import math
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))

from ConfigureCommonLocomotionPack import (
    ASSETS, PLAYER_SKELETON, get_position, load, prop, require,
    retarget_sequences, sample_pose, save,
)
from ConfigureBowBasicShot import guard, make_tag

ROOT = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/Bow/"
SOURCE = "Attack_Jump/AS_Bow_Attack_Jump_B"
DEST = "/Game/LocalRPGAnimations/Bow/Skills/RetreatShot"
SEQ = DEST + "/A_BowRetreatShot"
MONTAGE = DEST + "/AM_BowRetreatShot"
TABLE = DEST + "/DT_BowRetreatShot"
DEFINITION = DEST + "/DA_Skill_BowRetreatShot"
ABILITY = DEST + "/GA_BowRetreatShot"
CLASS = DEST + "/DA_Class_BowArcher"
PROFILE = DEST + "/DA_Bow_Development"
TAG = "Player.Ability.Skill.Bow.RetreatShot"
RELEASE = "BowRetreatShotRelease"
SHARED_MONTAGE = "/Game/Blueprints/Character/Player/Anim/Montage/AM_PlayerSkill"
TABLE_TEMPLATE = "/Game/Blueprints/GameData/Skill/DT_Skill"
ICON = "/Game/Effects/Packs/RPGEffects/Textures/T_Movement_Arrow"
COOLDOWN = 6.0
DAMAGE = 30.0  # provisional game balance, no real ballistic model
RELEASE_FRACTION = .45  # provisional presentation cue, measured against clip length


def root_samples(sequence):
    length = sequence.get_play_length()
    start = get_position(sample_pose(sequence, 0.), "root")
    samples = []
    for i in range(21):
        t = length * i / 20.
        pose = sample_pose(sequence, t)
        delta = get_position(pose, "root") - start
        samples.append({"t": t, "root": [delta.x, delta.y, delta.z],
                        "hand_separation": (get_position(pose, "hand_l")
                                            - get_position(pose, "hand_r")).length()})
    return {"length": length, "samples": samples}


def check_motion(report):
    dx, dy, dz = report["samples"][-1]["root"]
    distance = math.hypot(dx, dy)
    require(all(math.isfinite(v) for v in (dx, dy, dz, distance)), "Invalid root data")
    require(dy < -30. and abs(dx) <= abs(dy) * .25 and distance <= 350.,
            "Expected bounded authored rearward game motion: " + str([dx, dy, dz]))


def scale_retreat_root(sequence, report):
    # Manny animation space faces +Y; the existing player mesh transform
    # maps local -Y to actor back. Preserve the authored timing and root
    # rotation, scaling only horizontal translation in the game clip.
    dx, dy, _ = report["samples"][-1]["root"]
    require(dy < -30. and abs(dx) <= abs(dy) * .25, "Retarget root is not rearward")
    distance = math.hypot(dx, dy)
    scalar = min(1., 320. / distance)
    frames = prop(sequence, "data_model_interface").get_number_of_frames()
    require(frames > 1, "Wrong root frame count")
    root = [ue.AnimPoseExtensions.get_bone_pose(
        sample_pose(sequence, sequence.get_play_length() * i / frames), "root", ue.AnimPoseSpaces.LOCAL)
        for i in range(frames + 1)]
    initial = root[0].translation
    positions = [ue.Vector(initial.x + (t.translation.x - initial.x) * scalar,
                           initial.y + (t.translation.y - initial.y) * scalar,
                           t.translation.z) for t in root]
    require(prop(sequence, "controller").set_bone_track_keys(
        "root", positions, [t.rotation for t in root], [t.scale3d for t in root]), "Failed to scale retreat root")
    return scalar


def no_overwrite(*paths):
    guard(*paths)
    require(not any(ASSETS.does_asset_exist(p) for p in paths), "Preserve existing local packages")


def create_asset(path, cls, factory):
    folder, name = path.rsplit("/", 1)
    asset = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory)
    require(asset, "Could not create " + path)
    return asset


def data_asset(path, cls):
    factory = ue.DataAssetFactory()
    factory.set_editor_property("data_asset_class", cls)
    return create_asset(path, cls, factory)


def full_body_slot():
    name = prop(prop(load(SHARED_MONTAGE), "slot_anim_tracks")[0], "slot_name")
    require(str(name) == "FullBodySlot", "Existing full-body slot contract changed")
    return name


def author_animation():
    no_overwrite(SEQ, MONTAGE)
    sequence = retarget_sequences({"A_BowRetreatShot": SOURCE}, DEST, source_root=ROOT)["A_BowRetreatShot"]
    # Retarget helper defaults to in-place. This dedicated montage retains the
    # authored root channel and lets CharacterMovement own obstacle sweeps.
    sequence.set_editor_property("force_root_lock", False)
    original = root_samples(sequence)
    scale = scale_retreat_root(sequence, original)
    report = root_samples(sequence)
    check_motion(report)
    sequence.set_editor_property("enable_root_motion", True)
    save(sequence)
    factory = ue.AnimMontageFactory()
    factory.set_editor_property("source_animation", sequence)
    factory.set_editor_property("target_skeleton", prop(sequence, "skeleton"))
    montage = create_asset(MONTAGE, ue.AnimMontage, factory)
    tracks = list(prop(montage, "slot_anim_tracks"))
    require(len(tracks) == 1, "Expected single montage slot")
    tracks[0].set_editor_property("slot_name", full_body_slot())
    montage.set_editor_property("slot_anim_tracks", tracks)
    ue.AnimationLibrary.add_animation_notify_track(montage, "Release")
    notify = ue.AnimationLibrary.add_animation_notify_event(
        montage, "Release", sequence.get_play_length() * RELEASE_FRACTION, ue.AnimNotify_PlayMontageNotify)
    require(notify is not None, "Could not author release")
    notify.set_editor_property("notify_name", RELEASE)
    save(montage)
    return {"original_motion": original, "motion_scale": scale, "retargeted_motion": report, "animation": verify_animation()}


def verify_animation():
    sequence, montage = load(SEQ), load(MONTAGE)
    require(prop(sequence, "skeleton") == load(PLAYER_SKELETON)
            and prop(sequence, "enable_root_motion"), "Wrong retreat skeleton or root motion")
    tracks = prop(montage, "slot_anim_tracks")
    events = ue.AnimationLibrary.get_animation_notify_events(montage)
    require(len(tracks) == 1 and prop(tracks[0], "slot_name") == full_body_slot()
            and prop(montage, "skeleton") == prop(sequence, "skeleton")
            and abs(montage.get_play_length() - sequence.get_play_length()) < .05,
            "Wrong retreat montage")
    require(len(events) == 1 and isinstance(prop(events[0], "notify"), ue.AnimNotify_PlayMontageNotify)
            and str(prop(prop(events[0], "notify"), "notify_name")) == RELEASE, "Wrong release notify")
    trigger = ue.AnimationLibrary.get_anim_notify_event_trigger_time(events[0])
    require(abs(trigger - sequence.get_play_length() * RELEASE_FRACTION) < .02, "Wrong release time")
    return {"sequence": SEQ, "source": ROOT + SOURCE, "montage": MONTAGE,
            "length": sequence.get_play_length(), "slot": str(full_body_slot()), "release": trigger}


def author_skill():
    no_overwrite(TABLE, DEFINITION, ABILITY, CLASS, PROFILE)
    verify_animation()
    native = ue.load_class(None, "/Script/Project_RPG.RPGBowRetreatShotAbility")
    instant = ue.load_class(None, "/Script/Project_RPG.RPGSkillExecutionPolicy_Instant")
    require(native and instant, "Build the retreat native classes first")
    tag = make_tag(TAG)
    icon = load(ICON)
    table = ASSETS.duplicate_asset(TABLE_TEMPLATE, TABLE)
    require(table, "Cannot create independent Bow skill table")
    row = {"Name": "BowRetreatShot", "SkillName": "BowRetreatShot",
           "AttackPower": DAMAGE, "ManaCost": 0., "IdentityGainAmount": 0.,
           "ToolTip": "뒤로 물러나며 사격합니다.", "SkillIcon": icon.get_path_name()}
    require(ue.DataTableFunctionLibrary.fill_data_table_from_json_string(
        table, json.dumps([row], ensure_ascii=False)), "Cannot author Bow row")

    definition = data_asset(DEFINITION, ue.RPGSkillDefinition)
    profile = prop(definition, "security_profile")
    profile.set_editor_property("maximum_server_hit_distance", 3500.)
    profile.set_editor_property("maximum_targets_per_query", 1)
    profile.set_editor_property("maximum_hits_per_activation", 1)
    for key, value in {
        "skill_name": "후퇴 사격", "skill_tag": tag, "skill_icon": icon,
        "skill_montage": load(MONTAGE), "base_cooldown": COOLDOWN,
        "default_execution_policy_class": instant,
        "skill_data_handle": ue.DataTableRowHandle(data_table=table, row_name="BowRetreatShot"),
        "security_profile": profile,
    }.items():
        definition.set_editor_property(key, value)
    factory = ue.BlueprintFactory()
    factory.set_editor_property("parent_class", native)
    ability = create_asset(ABILITY, ue.Blueprint, factory)
    ue.BlueprintEditorLibrary.compile_blueprint(ability)
    defaults = ue.get_default_object(ability.generated_class())
    defaults.set_editor_property("skill_definition", definition)
    require(prop(defaults, "skill_definition") == definition, "Skill definition not assigned")

    archer = data_asset(CLASS, ue.RPGPlayerClassDefinition)
    archer.set_editor_property("class_id", "BowArcher")
    archer.set_editor_property("allowed_weapon_types", [ue.RPGGladiatorWeaponType.BOW])
    archer.set_editor_property("skills", [
        ue.RPGPlayerClassSkill(definition=definition, ability_class=ability.generated_class())])
    # Creation never auto-acquires; only the explicit unauthenticated development profile does.
    archer.set_editor_property("default_skill_slots", [])
    dev = data_asset(PROFILE, ue.RPGPlayerClassDevelopmentProfile)
    dev.set_editor_property("class_definition", archer)
    dev.set_editor_property("acquired_skills", [ue.RPGPlayerClassDevelopmentSkill(
        skill_tag=tag, save_data=ue.RPGSkillSaveData(skill_level=1, selected_refinement_indices=[-1, -1, -1]))])
    dev.set_editor_property("skill_slots", [tag])
    for asset in (table, definition, ability, archer, dev):
        save(asset)
    return verify_skill()


def verify_skill():
    table, definition, ability, archer, dev = map(load, (TABLE, DEFINITION, ABILITY, CLASS, PROFILE))
    rows = json.loads(ue.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    require(len(rows) == 1 and rows[0]["Name"] == "BowRetreatShot"
            and abs(rows[0]["AttackPower"] - DAMAGE) < .001, "Wrong Bow-only row")
    binding = list(prop(archer, "skills"))
    acquired = list(prop(dev, "acquired_skills"))
    slots = list(prop(dev, "skill_slots"))
    tag = make_tag(TAG).export_text()
    require(prop(definition, "skill_tag").export_text() == tag
            and prop(definition, "skill_montage") == load(MONTAGE)
            and abs(prop(definition, "base_cooldown") - COOLDOWN) < .001
            and not prop(definition, "great_sword_rage_skill"), "Wrong skill data")
    require(len(binding) >= 1 and prop(binding[0], "definition") == definition
            and prop(binding[0], "ability_class") == ability.generated_class()
            and prop(ue.get_default_object(ability.generated_class()), "skill_definition") == definition
            and str(prop(archer, "class_id")) == "BowArcher"
            and list(prop(archer, "allowed_weapon_types")) == [ue.RPGGladiatorWeaponType.BOW]
            and not prop(archer, "default_skill_slots"), "Wrong Bow class binding")
    require(prop(dev, "class_definition") == archer and len(acquired) == len(slots) == len(binding)
            and prop(acquired[0], "skill_tag").export_text() == tag
            and slots[0].export_text() == tag, "Wrong explicit development grant")
    if len(binding) >= 2:
        rapid = make_tag("Player.Ability.Skill.Bow.RapidShot").export_text()
        require(prop(prop(binding[1], "definition"), "skill_tag").export_text() == rapid
                and prop(acquired[1], "skill_tag").export_text() == rapid
                and slots[1].export_text() == rapid, "Wrong second Bow skill extension")
    return {"skill": TAG, "cooldown": COOLDOWN, "damage": DAMAGE, "class": CLASS,
            "profile": PROFILE, "development_slot": 1, "creation_slots": 0}


def validate_saved_skill_assets():
    registry = ue.AssetRegistryHelpers.get_asset_registry()
    settings = ue.ValidateAssetsSettings()
    settings.set_editor_property("validation_usecase", ue.DataValidationUsecase.SCRIPT)
    settings.set_editor_property("show_if_no_failures", False)
    assets = [registry.get_asset_by_object_path(load(path).get_path_name())
              for path in (DEFINITION, CLASS, PROFILE)]
    problems, validation = ue.get_editor_subsystem(ue.EditorValidatorSubsystem).validate_assets_with_settings(
        assets, settings)
    require(not problems and validation.get_editor_property("num_valid") == len(assets),
            "Retreat skill/class/profile failed engine data validation")
    return validation.get_editor_property("num_valid")


def main():
    stage = os.environ.get("RPG_BOW_RETREAT_STAGE", "verify")
    if stage == "inspect":
        result = {"source": ROOT + SOURCE, "motion": root_samples(load(ROOT + SOURCE))}
    elif stage == "animation":
        result = author_animation()
    elif stage == "skill":
        result = author_skill()
    elif stage == "verify":
        result = {"animation": verify_animation(), "skill": verify_skill(), "validated_assets": validate_saved_skill_assets()}
    else:
        raise RuntimeError("Unknown Bow retreat stage")
    if os.environ.get("RPG_BOW_RETREAT_PROOF"):
        Path(os.environ["RPG_BOW_RETREAT_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_RETREAT_COMPLETE " + stage)


if __name__ == "__main__":
    main()