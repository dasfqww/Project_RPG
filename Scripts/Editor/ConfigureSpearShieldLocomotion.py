"""Retarget the knight's normal armed gait from the owned Spear pack to PlayerManny.

RPG_PACK_STAGE=compare compares the available stances to the authored shield block.
Use author only with RPG_PACK_PRIVATE_ROOT pointing at a physical project copy.
The default verify stage reads the saved local assets.
"""
import json
import math
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (
    ASSETS, AUDIO, PLAYER_SKELETON, SOURCE_SKELETON, add_footsteps, audit, foot_contacts,
    gait_speed, get_position, load, prop, rebuild_common_profile, require, retarget_sequences,
    sample_pose, save,
)

SPEAR = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/Spear/"
MOTION = SPEAR + "Movement/"
DEST = "/Game/LocalRPGAnimations/SpearShield"
PROFILE = DEST + "/BS_SpearShieldNormalPack"
FALLBACK = "/Game/Blueprints/Character/Player/Anim/BlendSpace/BS_Unarmed"
IDLE = "A_SpearShieldIdle"
WALK = "A_SpearShieldWalk"
RUN = "A_SpearShieldRun"
SPRINT = "A_SpearShieldSprint"
PACK_GAITS = {WALK: "Walk", RUN: "Jogging", SPRINT: "Run"}


def movement_clip(gait, family, in_place):
    base = f"{gait}/Base/{family}/"
    name = f"AS_Sphere_{gait}_{family}_F"
    return base + ("InPlace/" + name + "_InPlace" if in_place else name)


def idle_clip(variant):
    return "Idle/Idle/AS_Sphere_Stand_Idle_" + variant


# The neutral endpoints of the authored spear-and-shield block match B_1 idle.
# The A moving family keeps the spear wrist closest to that stance across all three gaits.
FAMILY = "A"
SOURCES = {IDLE: idle_clip("B_1"), **{name: movement_clip(gait, FAMILY, True) for name, gait in PACK_GAITS.items()}}


def arm_points(pose, side):
    world = ue.AnimPoseSpaces.WORLD
    torso = ue.AnimPoseExtensions.get_bone_pose(pose, "spine_03", world)
    wrist = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_" + side, world)
    points = [get_position(pose, bone + "_" + side) for bone in ("lowerarm", "hand", "middle_01", "index_01")]
    # Two orthogonal points include the palm orientation as well as its position in the comparison.
    points.extend(ue.MathLibrary.transform_location(wrist, axis) for axis in (ue.Vector(15, 0, 0), ue.Vector(0, 15, 0)))
    return [ue.MathLibrary.inverse_transform_location(torso, point) for point in points]


def hands_at(clip, fraction):
    pose = sample_pose(clip, clip.get_play_length() * fraction)
    return {side: arm_points(pose, side) for side in ("l", "r")}


def shield_reference():
    block = SPEAR + "Shield/Idle/AS_Spear_Shield_Block_"
    return [hands_at(load(block + "Start"), 0.), hands_at(load(block + "End"), 1.)]


def hand_errors(clip, reference):
    samples = [hands_at(clip, i / 20.) for i in range(21)]
    result = {}
    for side in ("l", "r"):
        errors = []
        for sample in samples:
            points = sample[side]
            errors.append(min(math.sqrt(sum((a - b).length() ** 2 for a, b in zip(points, ref[side])) / len(points))
                              for ref in reference))
        result[side] = {"average_cm": sum(errors) / len(errors), "max_cm": max(errors)}
    return result


def compare():
    reference = shield_reference()
    clips = [idle_clip(name) for name in ("A_1", "A_2", "B_1", "B_2", "B_3", "B_4", "B_5")]
    clips += [movement_clip(gait, family, True) for gait in PACK_GAITS.values() for family in "ABCD"]
    return {name: hand_errors(load(MOTION + name), reference) for name in clips}


def guard_output():
    named_root = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(named_root, "Set RPG_PACK_PRIVATE_ROOT to the private project")
    root = Path(named_root).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    output = root / "Content" / DEST.removeprefix("/Game/")
    require(root == actual and output.resolve() == output.absolute(), "Refusing non-private output")
    require(not any(ASSETS.does_asset_exist(DEST + "/" + name) for name in (*SOURCES, "BS_SpearShieldNormalPack")),
            "Local gait assets already exist")


def samples():
    raw = {name: gait_speed(movement_clip(gait, FAMILY, False), MOTION) for name, gait in PACK_GAITS.items()}
    require(raw[WALK] < raw[RUN] < raw[SPRINT], "Authored gait speeds are out of order")
    speeds = {IDLE: 0., WALK: min(raw[WALK], 240.), RUN: 400., SPRINT: 560.}
    rates = {name: speeds[name] / raw[name] if name in raw else 1. for name in SOURCES}
    return raw, speeds, rates


def author():
    guard_output()
    audit()
    source_skeleton = load(SOURCE_SKELETON)
    for path in SOURCES.values():
        src = load(MOTION + path)
        require(prop(src, "skeleton") == source_skeleton and not prop(src, "enable_root_motion"),
                "Expected a pack in-place gait: " + path)
    _, speeds, rates = samples()
    sequences = retarget_sequences(SOURCES, DEST, source_root=MOTION)
    for name, sequence in sequences.items():
        if name in PACK_GAITS:
            add_footsteps(sequence, foot_contacts(sequence))
        save(sequence)
    blend = ASSETS.duplicate_asset(FALLBACK, PROFILE)
    require(isinstance(blend, ue.BlendSpace1D), "Expected neutral 1D fallback")
    axes = list(prop(blend, "blend_parameters"))
    require(abs(prop(axes[0], "min")) < .01 and abs(prop(axes[0], "max") - 400.) < .01, "Neutral speed axis changed")
    axes[0].set_editor_property("max", speeds[SPRINT])
    blend.set_editor_property("blend_parameters", axes)
    data = []
    for name, sequence in sequences.items():
        item = ue.BlendSample()
        item.set_editor_property("animation", sequence)
        item.set_editor_property("sample_value", ue.Vector(speeds[name], 0., 0.))
        item.set_editor_property("rate_scale", rates[name])
        data.append(item)
    blend.set_editor_property("sample_data", data)
    rebuild_common_profile(blend)
    save(blend)


def verify():
    profile = load(PROFILE)
    skeleton = load(PLAYER_SKELETON)
    raw, speeds, rates = samples()
    axis = prop(profile, "blend_parameters")[0]
    require(isinstance(profile, ue.BlendSpace1D) and prop(profile, "skeleton") == skeleton
            and abs(prop(axis, "min")) < .01 and abs(prop(axis, "max") - speeds[SPRINT]) < .01
            and not prop(axis, "wrap_input"), "Invalid knight speed axis or skeleton")
    source_ref = shield_reference()
    result = {}
    for item in prop(profile, "sample_data"):
        seq = prop(item, "animation")
        name = seq.get_name()
        require(name in SOURCES and name not in result and seq == load(DEST + "/" + name), "Unexpected gait sample")
        src = load(MOTION + SOURCES[name])
        require(prop(seq, "skeleton") == skeleton and not prop(seq, "enable_root_motion") and prop(seq, "force_root_lock")
                and abs(seq.get_play_length() - src.get_play_length()) < .05, "Invalid in-place retarget: " + name)
        point = prop(item, "sample_value")
        require(abs(point.x - speeds[name]) < .01 and abs(point.y) < .01 and abs(point.z) < .01
                and abs(prop(item, "rate_scale") - rates[name]) < .0001
                and not prop(item, "mirror") and not prop(item, "use_single_frame_for_blending"), "Invalid sample: " + name)
        events = ue.AnimationLibrary.get_animation_notify_events(seq)
        require(len(events) == (2 if name in PACK_GAITS else 0), "Unexpected gait notify count")
        contacts = {}
        for event in events:
            notify = prop(event, "notify")
            require(isinstance(notify, ue.RPGAnimNotify_Footstep) and prop(notify, "audio_data") == load(AUDIO),
                    "Unexpected footstep")
            contacts[str(prop(notify, "foot_bone"))] = ue.AnimationLibrary.get_anim_notify_event_trigger_time(event)
        require(set(contacts) == ({"foot_l", "foot_r"} if name in PACK_GAITS else set()), "Invalid foot contacts")
        result[name] = {"source": src.get_path_name(), "speed": point.x, "rate": prop(item, "rate_scale"),
                        "seconds": seq.get_play_length(), "foot_contacts": contacts, "hands": hand_errors(seq, source_ref)}
    require(set(result) == set(SOURCES) and ue.Project_RPGEditorUtilities.verify_common_locomotion_blend_space(profile),
            "Missing knight gaits or invalid runtime interpolation")
    return {"profile": profile.get_path_name(), "source_speeds": raw, "clips": result}


if __name__ == "__main__":
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in {"compare", "author", "verify"}, "Unknown knight gait stage")
    if stage == "author":
        author()
    result = compare() if stage == "compare" else verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_SPEAR_SHIELD_GAIT_COMPLETE " + stage)