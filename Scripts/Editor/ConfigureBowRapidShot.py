"""Author the optional Bow mobile burst and extend the existing development
class/profile without changing weapon grants, shared ABP, or retreat assets.
Only the new packages and physical private copies of the two class assets may
be written. Run animation then skill, and verify in a fresh process.
"""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import ASSETS, PLAYER_SKELETON, load, prop, require, retarget_sequences, save
from ConfigureBowBasicShot import guard, make_tag, slot_name
import ConfigureBowRetreatShot as retreat

ROOT = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/Bow/"
SOURCE = "Skill/InPlace/AS_Bow_Skill_7_InPlace"
DEST = "/Game/LocalRPGAnimations/Bow/Skills/RapidShot"
SEQ = DEST + "/A_BowRapidShot"
MONTAGE = DEST + "/AM_BowRapidShot"
TABLE = DEST + "/DT_BowRapidShot"
DEFINITION = DEST + "/DA_Skill_BowRapidShot"
ABILITY = DEST + "/GA_BowRapidShot"
TAG = "Player.Ability.Skill.Bow.RapidShot"
CLASS, PROFILE = retreat.CLASS, retreat.PROFILE
RELEASES = (("BowRapidShotRelease1", .50), ("BowRapidShotRelease2", .70), ("BowRapidShotRelease3", .92))
ICON = "/Game/Effects/Packs/RPGEffects/Textures/T_Movement_Arrows"
COOLDOWN = 5.0
DAMAGE = 15.0  # provisional per-hit game balance, three distinct releases


def author_animation():
    retreat.no_overwrite(SEQ, MONTAGE)
    sequence = retarget_sequences({"A_BowRapidShot": SOURCE}, DEST, source_root=ROOT)["A_BowRapidShot"]
    save(sequence)
    factory = ue.AnimMontageFactory()
    factory.set_editor_property("source_animation", sequence)
    factory.set_editor_property("target_skeleton", prop(sequence, "skeleton"))
    montage = retreat.create_asset(MONTAGE, ue.AnimMontage, factory)
    tracks = list(prop(montage, "slot_anim_tracks"))
    require(len(tracks) == 1, "Expected single montage slot")
    tracks[0].set_editor_property("slot_name", slot_name())
    montage.set_editor_property("slot_anim_tracks", tracks)
    ue.AnimationLibrary.add_animation_notify_track(montage, "Release")
    for name, time in RELEASES:
        notify = ue.AnimationLibrary.add_animation_notify_event(
            montage, "Release", time, ue.AnimNotify_PlayMontageNotify)
        require(notify is not None, "Cannot author " + name)
        notify.set_editor_property("notify_name", name)
    save(montage)
    return verify_animation()


def verify_animation():
    sequence, montage = load(SEQ), load(MONTAGE)
    require(prop(sequence, "skeleton") == load(PLAYER_SKELETON)
            and not prop(sequence, "enable_root_motion") and prop(sequence, "force_root_lock")
            and not ue.AnimationLibrary.get_animation_notify_events(sequence), "Wrong mobile clip")
    tracks = prop(montage, "slot_anim_tracks")
    events = ue.AnimationLibrary.get_animation_notify_events(montage)
    require(len(tracks) == 1 and prop(tracks[0], "slot_name") == slot_name()
            and prop(montage, "skeleton") == prop(sequence, "skeleton")
            and abs(montage.get_play_length() - sequence.get_play_length()) < .05
            and abs(sequence.get_play_length() - load(ROOT + SOURCE).get_play_length()) < .05,
            "Wrong upper-body montage")
    require(len(events) == len(RELEASES), "Wrong release count")
    actual = []
    for event, (name, time) in zip(events, RELEASES):
        notify = prop(event, "notify")
        trigger = ue.AnimationLibrary.get_anim_notify_event_trigger_time(event)
        require(isinstance(notify, ue.AnimNotify_PlayMontageNotify)
                and str(prop(notify, "notify_name")) == name and abs(trigger - time) < .02,
                "Wrong ordered release " + name)
        actual.append(trigger)
    return {"sequence": SEQ, "source": ROOT + SOURCE, "montage": MONTAGE,
            "length": sequence.get_play_length(), "slot": str(slot_name()), "releases": actual}


def author_skill():
    retreat.no_overwrite(TABLE, DEFINITION, ABILITY)
    guard(CLASS, PROFILE)
    retreat.verify_skill()
    verify_animation()
    archer, dev = load(CLASS), load(PROFILE)
    binding, acquired, slots = [list(prop(obj, field)) for obj, field in (
        (archer, "skills"), (dev, "acquired_skills"), (dev, "skill_slots"))]
    require(len(binding) == len(acquired) == len(slots) == 1, "Expected unextended original Bow profile")
    native = ue.load_class(None, "/Script/Project_RPG.RPGBowRapidShotAbility")
    instant = ue.load_class(None, "/Script/Project_RPG.RPGSkillExecutionPolicy_Instant")
    require(native and instant, "Build the rapid skill first")
    tag, icon = make_tag(TAG), load(ICON)
    table = ASSETS.duplicate_asset(retreat.TABLE_TEMPLATE, TABLE)
    require(table, "Cannot create independent Bow rapid table")
    row = {"Name": "BowRapidShot", "SkillName": "BowRapidShot",
           "AttackPower": DAMAGE, "ManaCost": 0., "IdentityGainAmount": 0.,
           "ToolTip": "이동하며 세 발을 연속으로 사격합니다.", "SkillIcon": icon.get_path_name()}
    require(ue.DataTableFunctionLibrary.fill_data_table_from_json_string(
        table, json.dumps([row], ensure_ascii=False)), "Cannot author rapid row")
    definition = retreat.data_asset(DEFINITION, ue.RPGSkillDefinition)
    profile = prop(definition, "security_profile")
    profile.set_editor_property("maximum_server_hit_distance", 3500.)
    profile.set_editor_property("maximum_targets_per_query", 1)
    profile.set_editor_property("maximum_hits_per_activation", 3)
    for key, value in {
        "skill_name": "연속 사격", "skill_tag": tag, "skill_icon": icon,
        "skill_montage": load(MONTAGE), "base_cooldown": COOLDOWN,
        "default_execution_policy_class": instant,
        "skill_data_handle": ue.DataTableRowHandle(data_table=table, row_name="BowRapidShot"),
        "security_profile": profile,
    }.items():
        definition.set_editor_property(key, value)
    factory = ue.BlueprintFactory()
    factory.set_editor_property("parent_class", native)
    ability = retreat.create_asset(ABILITY, ue.Blueprint, factory)
    ue.BlueprintEditorLibrary.compile_blueprint(ability)
    ue.get_default_object(ability.generated_class()).set_editor_property("skill_definition", definition)
    binding.append(ue.RPGPlayerClassSkill(definition=definition, ability_class=ability.generated_class()))
    acquired.append(ue.RPGPlayerClassDevelopmentSkill(
        skill_tag=tag, save_data=ue.RPGSkillSaveData(skill_level=1, selected_refinement_indices=[-1, -1, -1])))
    slots.append(tag)
    archer.set_editor_property("skills", binding)
    dev.set_editor_property("acquired_skills", acquired)
    dev.set_editor_property("skill_slots", slots)
    for asset in (table, definition, ability, archer, dev):
        save(asset)
    return verify_skill()


def verify_skill():
    retreat.verify_skill()
    table, definition, ability, archer, dev = map(load, (TABLE, DEFINITION, ABILITY, CLASS, PROFILE))
    rows = json.loads(ue.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    require(len(rows) == 1 and rows[0]["Name"] == "BowRapidShot"
            and abs(rows[0]["AttackPower"] - DAMAGE) < .001, "Wrong rapid row")
    binding, acquired, slots = [list(prop(obj, field)) for obj, field in (
        (archer, "skills"), (dev, "acquired_skills"), (dev, "skill_slots"))]
    tag = make_tag(TAG).export_text()
    security = prop(definition, "security_profile")
    require(prop(definition, "skill_tag").export_text() == tag
            and prop(definition, "skill_montage") == load(MONTAGE)
            and abs(prop(definition, "base_cooldown") - COOLDOWN) < .001
            and prop(security, "maximum_hits_per_activation") == 3
            and prop(security, "maximum_targets_per_query") == 1
            and not prop(definition, "great_sword_rage_skill"), "Wrong rapid skill data")
    require(len(binding) == len(acquired) == len(slots) and len(binding) >= 2
            and prop(binding[1], "definition") == definition
            and prop(binding[1], "ability_class") == ability.generated_class()
            and prop(ue.get_default_object(ability.generated_class()), "skill_definition") == definition
            and prop(acquired[1], "skill_tag").export_text() == tag and slots[1].export_text() == tag,
            "Wrong second class skill binding")
    return {"skill": TAG, "cooldown": COOLDOWN, "damage_per_hit": DAMAGE,
            "class": CLASS, "profile": PROFILE, "development_slot": 2, "creation_slots": 0}


def validate_saved_skill_assets():
    registry = ue.AssetRegistryHelpers.get_asset_registry()
    settings = ue.ValidateAssetsSettings()
    settings.set_editor_property("validation_usecase", ue.DataValidationUsecase.SCRIPT)
    settings.set_editor_property("show_if_no_failures", False)
    assets = [registry.get_asset_by_object_path(load(path).get_path_name())
              for path in (retreat.DEFINITION, DEFINITION, CLASS, PROFILE)]
    problems, validation = ue.get_editor_subsystem(ue.EditorValidatorSubsystem).validate_assets_with_settings(
        assets, settings)
    require(not problems and validation.get_editor_property("num_valid") == len(assets),
            "Bow skills/class/profile failed data validation")
    return validation.get_editor_property("num_valid")


def main():
    stage = os.environ.get("RPG_BOW_RAPID_STAGE", "verify")
    if stage == "animation":
        result = author_animation()
    elif stage == "skill":
        result = author_skill()
    elif stage == "verify":
        result = {"animation": verify_animation(), "skill": verify_skill(),
                  "validated_assets": validate_saved_skill_assets()}
    else:
        raise RuntimeError("Unknown Bow rapid stage")
    if os.environ.get("RPG_BOW_RAPID_PROOF"):
        Path(os.environ["RPG_BOW_RAPID_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_RAPID_COMPLETE " + stage)


if __name__ == "__main__":
    main()
