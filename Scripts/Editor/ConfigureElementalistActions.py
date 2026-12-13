"""Author the optional staff action profile. Public layer and weapon setup are separate."""
import json
import math
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (
    ASSETS, PLAYER_SKELETON, audit, get_position, load, prop, require, retarget_sequences, sample_pose, save,
)
from ConfigureBowActionMotions import BASE_MONTAGE, BASE_SEQUENCE, create_carry_montage, replace_roll_pose, verify_roll
from ConfigureBowRetreatShot import data_asset
from ConfigureElementalistMotions import DEST, IDLE, ROOT, guard
from ConfigureElementalistSpells import lean_staff, staff_clearance

FOLDER = DEST + "/Actions"
PROFILE = FOLDER + "/DA_ElementalistActions"
JUMP_PHASES = ("Start", "Start_F", "Air_Loop", "End_1", "End_Walk", "End_Run")
JUMPS = {f"Jump_{phase}": f"Jump/D/InPlace/AS_Sphere_Jump_D_{phase}_InPlace" for phase in JUMP_PHASES}
SOURCES = dict(JUMPS, Draw="Fight_Ready_End/AS_Spear_Fight_Ready_4", Stow="Fight_Ready_End/AS_Spear_Fight_End_4",
               RollBody="Roll/Base/D/InPlace/AS_Spear_Roll_Base_D_F_InPlace")
ACTIONS = ("Draw", "Stow", "Roll")


def sequence(action):
    return FOLDER + "/A_Elementalist" + action


def montage(action):
    return FOLDER + "/AM_Elementalist" + action


def clear_roll(clip):
    # At the two low points, move the staff arm out from under the rolling torso.
    # Turn the wrist during the inversion so the long end does not spear the floor.
    # Degrees of component-space Y rotation, keyed at 60 Hz on the common roll clock.
    frames = prop(clip, "data_model_interface").get_number_of_frames()
    require(frames == 50 and abs(clip.get_play_length() - frames / 60.) < .001, "Roll clock changed")
    poses = [sample_pose(clip, i / 60.) for i in range(frames + 1)]
    for bone, start, angles in (
        ("upperarm_r", 10, (8, 21, 34, 45, 50, 39, 20, 10, 0, 0, 4, 11, 18, 17, 10, 3)),
        ("hand_r", 15, (-10, -31, -44, -38, -24, -6)),
    ):
        values, rotations = [], []
        for i, pose in enumerate(poses):
            local = ue.AnimPoseExtensions.get_bone_pose(pose, bone, ue.AnimPoseSpaces.LOCAL)
            world = ue.AnimPoseExtensions.get_bone_pose(pose, bone, ue.AnimPoseSpaces.WORLD).rotation
            angle = math.radians(angles[i - start]) / 2 if start <= i < start + len(angles) else 0.
            delta = ue.Quat(0., math.sin(angle), 0., math.cos(angle))
            values.append(local)
            rotations.append(local.rotation * world.inversed() * delta * world)
        require(prop(clip, "controller").set_bone_track_keys(bone, [v.translation for v in values],
                rotations, [v.scale3d for v in values], False), "Roll arm correction failed " + bone)
    save(clip)


def author():
    guard([sequence(action) for action in SOURCES] + [sequence("Roll"), PROFILE] + [montage(a) for a in ACTIONS])
    clips = retarget_sequences({"A_Elementalist" + name: path for name, path in SOURCES.items()},
                               FOLDER, ROOT + "Spear/")
    lean_staff(clips["A_ElementalistJump_End_Run"], 3, 20, 39, 45.)
    for clip in clips.values():
        save(clip)
    for action in ("Draw", "Stow"):
        create_carry_montage("AM_Elementalist" + action, load(sequence(action)), FOLDER)
    # Preserve the common root trajectory, invulnerability and cancel windows.
    roll = ASSETS.duplicate_asset(BASE_SEQUENCE, sequence("Roll"))
    replace_roll_pose(roll, load(sequence("RollBody")))
    clear_roll(roll)
    asset = ASSETS.duplicate_asset(BASE_MONTAGE, montage("Roll"))
    tracks = list(prop(asset, "slot_anim_tracks"))
    original, reference = tracks[0].export_text(), load(BASE_SEQUENCE).get_path_name()
    require(reference in original and tracks[0].import_text(original.replace(reference, roll.get_path_name())),
            "Missing common roll segment")
    asset.set_editor_property("slot_anim_tracks", tracks)
    save(asset)
    profile = data_asset(PROFILE, ue.load_class(None, "/Script/Project_RPG.RPGWeaponActionProfile"))
    for action in ACTIONS:
        profile.set_editor_property(action.lower(), load(montage(action)))
    profile.set_editor_property("JumpClips", [load(sequence(name)) for name in JUMPS])
    save(profile)


def verify():
    profile = load(PROFILE)
    require(list(prop(profile, "JumpClips")) == [load(sequence(name)) for name in JUMPS], "Wrong jump order")
    for name, source in SOURCES.items():
        clip = load(sequence(name))
        require(prop(clip, "skeleton") == load(PLAYER_SKELETON) and not prop(clip, "enable_root_motion")
                and prop(clip, "force_root_lock") and not ue.AnimationLibrary.get_animation_notify_events(clip)
                and abs(clip.get_play_length() - load(ROOT + "Spear/" + source).get_play_length()) < .01,
                "Unexpected action " + name)
    lengths = {}
    for action in ACTIONS:
        asset = load(montage(action))
        require(prop(profile, action.lower()) == asset and asset.get_first_anim_reference() == load(sequence(action)),
                "Wrong " + action + " montage")
        if action != "Roll":
            require(str(prop(prop(asset, "slot_anim_tracks")[0], "slot_name")) == "UpperBodySlot",
                    "Wrong carry slot " + action)
        lengths[action] = asset.get_play_length()
    verify_roll(montage("Roll"), sequence("Roll"))
    idle = sample_pose(load(DEST + "/" + IDLE), 0.)
    errors = {}
    for action, end in (("Draw", True), ("Stow", False), ("Jump_Start", False), ("Jump_End_1", True),
                        ("RollBody", False), ("RollBody", True)):
        clip = load(sequence(action))
        pose = sample_pose(clip, clip.get_play_length() if end else 0.)
        error = max((get_position(pose, hand) - get_position(idle, hand)).length() for hand in ("hand_l", "hand_r"))
        require(error < 6., "Hand discontinuity " + action)
        errors[action + ("_end" if end else "_start")] = error
    clearance = {}
    for action in (*JUMPS, *ACTIONS):
        clip = load(sequence(action))
        clearance[action] = staff_clearance([sample_pose(clip, clip.get_play_length() * i / 100.) for i in range(101)])
        require(clearance[action] > 1., "Staff intersects ground " + action)
    return dict(hand_error_cm=errors, clearance_cm=clearance, durations=lengths)


def main():
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in ("author", "verify"), "Unknown stage")
    audit()
    if stage == "author":
        author()
    result = verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_ELEMENTALIST_ACTIONS_COMPLETE " + stage)


if __name__ == "__main__":
    main()
