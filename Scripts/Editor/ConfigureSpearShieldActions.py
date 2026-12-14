"""Knight action profile. Use RPG_KNIGHT_PRIVATE_ROOT for authoring in a physical project copy."""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (ASSETS, PLAYER_SKELETON, load, prop, require, retarget_sequences,
                                          save, get_position, sample_pose)
from ConfigureBowActionMotions import (BASE_MONTAGE, BASE_SEQUENCE, create_carry_montage, replace_roll_pose,
                                       insert_jump_branch, verify_roll)
from ConfigureBowRetreatShot import data_asset
from ConfigureSpearShieldEquipment import ACTOR, guard
from ConfigureSpearShieldLocomotion import SPEAR, DEST as NORMAL
from BindSpearShieldLocomotion import MASTER, CHILD, compile_bp, verify as verify_layer
from BindBowLocomotionProfile import public_dependencies

DEST = NORMAL + "/Actions"
PROFILE = DEST + "/DA_SpearShieldActions"
PHASES = ("Start", "Start_F", "Air_Loop", "End_1", "End_Walk", "End_Run")
JUMPS = {f"A_SpearShieldJump_{p}": f"Jump/A/InPlace/AS_Sphere_Jump_A_{p}_InPlace" for p in PHASES}
SOURCES = dict(JUMPS, A_SpearShieldDraw="Fight_Ready_End/AS_Spear_Fight_Ready_1",
               A_SpearShieldStow="Fight_Ready_End/AS_Spear_Fight_End_1",
               A_SpearShieldRollBody="Roll/Base/A/InPlace/AS_Spear_Roll_Base_A_F_InPlace")
ACTIONS = ("Draw", "Stow", "Roll")


def path(name):
    return DEST + "/" + name


def author():
    guard(*(path(k) for k in list(SOURCES) + ["A_SpearShieldRoll"] + ["AM_SpearShield" + k for k in ACTIONS]), PROFILE)
    clips = retarget_sequences(SOURCES, DEST, source_root=SPEAR)
    for clip in clips.values():
        save(clip)
    for action in ("Draw", "Stow"):
        create_carry_montage("AM_SpearShield" + action, clips["A_SpearShield" + action], destination=DEST)
    roll = ASSETS.duplicate_asset(BASE_SEQUENCE, path("A_SpearShieldRoll"))
    replace_roll_pose(roll, clips["A_SpearShieldRollBody"])
    montage = ASSETS.duplicate_asset(BASE_MONTAGE, path("AM_SpearShieldRoll"))
    tracks = list(prop(montage, "slot_anim_tracks"))
    old, reference = tracks[0].export_text(), load(BASE_SEQUENCE).get_path_name()
    require(reference in old and tracks[0].import_text(old.replace(reference, roll.get_path_name())), "Roll source")
    montage.set_editor_property("slot_anim_tracks", tracks)
    save(montage)
    profile = data_asset(PROFILE, ue.load_class(None, "/Script/Project_RPG.RPGWeaponActionProfile"))
    for action in ACTIONS:
        profile.set_editor_property(action.lower(), load(path("AM_SpearShield" + action)))
    profile.set_editor_property("JumpClips", [load(path(k)) for k in JUMPS])
    save(profile)


def bind():
    root = guard()
    for package in (MASTER, CHILD, ACTOR):
        output = root / "Content" / (package[6:] + ".uasset")
        require(output.resolve() == output and output.is_file(), "Expected private packages")
    master, child, bp = load(MASTER), load(CHILD), load(ACTOR)
    insert_jump_branch(master)
    for asset in (master, child, bp):
        compile_bp(asset)
    actor = ue.get_default_object(bp.generated_class())
    require(not prop(actor, "OptionalActionProfilePath"), "Preserve existing actions")
    actor.set_editor_property("OptionalActionProfilePath", load(PROFILE).get_path_name())
    for asset in (master, child, bp):
        save(asset)


def verify(bound=True):
    profile = load(PROFILE)
    require(list(prop(profile, "JumpClips")) == [load(path(k)) for k in JUMPS], "Wrong jump order")
    for k in SOURCES:
        clip = load(path(k))
        require(prop(clip, "skeleton") == load(PLAYER_SKELETON) and not prop(clip, "enable_root_motion")
                and prop(clip, "force_root_lock") and not ue.AnimationLibrary.get_animation_notify_events(clip),
                "Wrong skeleton or movement policy " + k)
    for action in ACTIONS:
        require(prop(profile, action.lower()) == load(path("AM_SpearShield" + action)), "Missing " + action)
    verify_roll(path("AM_SpearShieldRoll"), path("A_SpearShieldRoll"))
    idle = load(NORMAL + "/A_SpearShieldIdle")
    errors = {}
    for action, end in (("Draw", 1), ("Stow", 0), ("RollBody", 0), ("Jump_Start", 0), ("Jump_End_1", 1)):
        clip = load(path("A_SpearShield" + action))
        errors[action] = max((get_position(sample_pose(clip, clip.get_play_length() * end), bone)
                              - get_position(sample_pose(idle, 0.), bone)).length() for bone in ("hand_l", "hand_r"))
        require(errors[action] < 6., "Pose discontinuity " + action)
    if bound:
        require(verify_layer()["jump"], "Missing jump branch")
        actor = ue.get_default_object(load(ACTOR).generated_class())
        require(prop(actor, "OptionalActionProfilePath") == profile.get_path_name(), "Missing weapon actions")
        require(not any(p.startswith(("/Game/LocalRPGAnimations", "/Game/Characters/Animations/Packs/RPG_Animations_Pack"))
                        for p in public_dependencies(ACTOR)), "Licensed dependency")
    return dict(hand_error_cm=errors, durations={k: prop(profile, k.lower()).get_play_length() for k in ACTIONS})


if __name__ == "__main__":
    stage = os.environ.get("RPG_KNIGHT_STAGE", "verify")
    if stage == "author":
        author()
    elif stage == "bind":
        bind()
    result = verify(stage != "author")
    if os.environ.get("RPG_KNIGHT_PROOF"):
        Path(os.environ["RPG_KNIGHT_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_KNIGHT_ACTIONS_COMPLETE " + stage)
