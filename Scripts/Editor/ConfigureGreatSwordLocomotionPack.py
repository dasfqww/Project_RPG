"""Optional normal GreatSword gait profile, authored only in a physical private project.

Base two-handed family was selected by the existing GreatSword hand-relative
grip comparison. Target-lock and rage graphs/assets are deliberately excluded.
With no stage, verify the saved profile without writing anything.
"""
import json
import math
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (ASSETS, PLAYER_SKELETON, AUDIO, audit,
    load, prop, require, retarget_sequences, gait_speed, foot_contacts, add_footsteps,
    save, rebuild_common_profile, sample_pose)

ROOT = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/TwoHand_Base/Movement/"
DEST = "/Game/LocalRPGAnimations/GreatSword"
PROFILE = DEST + "/BS_GreatSwordNormalPack"
FALLBACK = "/Game/Blueprints/Character/Player/Anim/BlendSpace/BS_DefaultLocomotion"
SOURCES = {"A_GreatSwordIdle": "Idle/Idle/AS_2Hand_Base_Stand_Idle_A_1"}
ROOT_CLIPS = {}
for gait in ("Walk", "Run", "Sprint"):
    name = "A_GreatSword" + gait
    ROOT_CLIPS[name] = f"{gait}/Type_A/Base/AS_2Hand_Base_{gait}_A_F"
    SOURCES[name] = f"{gait}/Type_A/Base/InPlace/AS_2Hand_Base_{gait}_A_F_InPlace"


def private_output():
    value = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(value, "Authoring requires an explicit private project")
    root = Path(value).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong private project")
    out = root / "Content/LocalRPGAnimations/GreatSword"
    require(out.resolve() == out.absolute(), "Refusing linked GreatSword output")
    return out


def grip_points(sequence):
    values = []
    for fraction in (0., .25, .5, .75):
        pose = sample_pose(sequence, sequence.get_play_length()*fraction)
        l = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_l", ue.AnimPoseSpaces.WORLD)
        r = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_r", ue.AnimPoseSpaces.WORLD)
        values.append(ue.MathLibrary.inverse_transform_location(r, l.translation))
    return values


def reference_grip():
    baseline = load(FALLBACK)
    idle = [prop(s, "animation") for s in prop(baseline, "sample_data")
            if abs(prop(s, "sample_value").x) < .01]
    require(len(idle) == 1, "Expected one existing GreatSword idle")
    points = grip_points(idle[0])
    return sum(points[1:], points[0]) / float(len(points))


def verify_clips():
    skeleton = load(PLAYER_SKELETON)
    reference = reference_grip()
    result = {}
    for name, relative in SOURCES.items():
        sequence, source = load(DEST + "/" + name), load(ROOT + relative)
        require(prop(sequence, "skeleton") == skeleton and not prop(sequence, "enable_root_motion")
                and prop(sequence, "force_root_lock"), "Wrong skeleton or root policy: " + name)
        require(sequence.get_play_length() > .1 and abs(sequence.get_play_length()-source.get_play_length()) < .05,
                "Retargeted duration changed: " + name)
        points = grip_points(sequence)
        error = max((v-reference).length() for v in points)
        # Existing idle grip is the weapon-socket reference; preserve the two-handed
        # relationship rather than picking an unrelated high-guard weapon pose.
        require(error <= 6., f"GreatSword grip is incompatible: {name} {error:.2f} cm")
        contacts = {}
        if name in ROOT_CLIPS:
            for event in ue.AnimationLibrary.get_animation_notify_events_for_track(sequence, "Footsteps"):
                notify = prop(event, "notify")
                require(isinstance(notify, ue.RPGAnimNotify_Footstep) and prop(notify, "audio_data") == load(AUDIO),
                        "Wrong surface footsteps: " + name)
                contacts[str(prop(notify, "foot_bone"))] = ue.AnimationLibrary.get_anim_notify_event_trigger_time(event)
            require(set(contacts) == {"foot_l", "foot_r"}, "Missing two foot contacts: " + name)
            require(len(ue.AnimationLibrary.get_animation_notify_events(sequence)) == 2, "Unexpected additional notify")
        else:
            require(not ue.AnimationLibrary.get_animation_notify_events(sequence), "Idle has unexpected notify")
        result[name] = {"source": source.get_path_name(), "seconds": sequence.get_play_length(),
                        "grip_error_cm": error, "contacts": contacts}
    return result


def author_clips():
    private_output()
    require(not any(ASSETS.does_asset_exist(DEST + "/" + name) for name in SOURCES),
            "Preserve existing GreatSword clips")
    sequences = retarget_sequences(SOURCES, DEST, source_root=ROOT)
    for name, sequence in sequences.items():
        if name in ROOT_CLIPS:
            add_footsteps(sequence, foot_contacts(sequence))
        save(sequence)
    return verify_clips()


def speeds_and_rates():
    source_speeds = {name: gait_speed(rel, source_root=ROOT) for name, rel in ROOT_CLIPS.items()}
    require(source_speeds["A_GreatSwordWalk"] < source_speeds["A_GreatSwordRun"] < source_speeds["A_GreatSwordSprint"],
            "Expected authored walk < run < sprint")
    speeds = {"A_GreatSwordIdle": 0.,
              "A_GreatSwordWalk": min(source_speeds["A_GreatSwordWalk"], 240.),
              "A_GreatSwordRun": 400., "A_GreatSwordSprint": 560.}
    rates = {name: speeds[name]/source_speeds[name] if name in source_speeds else 1. for name in SOURCES}
    return source_speeds, speeds, rates


def author_profile():
    private_output()
    verify_clips()
    require(not ASSETS.does_asset_exist(PROFILE), "Preserve existing GreatSword profile")
    source_speeds, speeds, rates = speeds_and_rates()
    candidate = ASSETS.duplicate_asset(FALLBACK, PROFILE)
    require(isinstance(candidate, ue.BlendSpace1D), "Expected existing one-dimensional GreatSword gait")
    axes = list(prop(candidate, "blend_parameters"))
    require(abs(prop(axes[0], "min")) < .01 and abs(prop(axes[0], "max")-400.) < .01,
            "Existing normal-locomotion speed contract changed")
    axes[0].set_editor_property("max", 560.)
    axes[0].set_editor_property("snap_to_grid", False)
    candidate.set_editor_property("blend_parameters", axes)
    samples = []
    for name in SOURCES:
        sample = ue.BlendSample()
        sample.set_editor_property("animation", load(DEST + "/" + name))
        sample.set_editor_property("sample_value", ue.Vector(speeds[name], 0., 0.))
        sample.set_editor_property("rate_scale", rates[name])
        samples.append(sample)
    candidate.set_editor_property("sample_data", samples)
    rebuild_common_profile(candidate)
    save(candidate)


def verify():
    clips = verify_clips()
    profile = load(PROFILE)
    source_speeds, speeds, rates = speeds_and_rates()
    axis = prop(profile, "blend_parameters")[0]
    require(isinstance(profile, ue.BlendSpace1D) and prop(profile, "skeleton") == load(PLAYER_SKELETON)
            and abs(prop(axis, "min")) < .01 and abs(prop(axis, "max")-560.) < .01 and not prop(axis, "wrap_input"),
            "Wrong GreatSword profile skeleton or speed axis")
    data = {}
    for sample in prop(profile,"sample_data"):
        sequence = prop(sample,"animation")
        name = sequence.get_name()
        require(name in clips and name not in data and sequence == load(DEST + "/" + name), "Wrong sample asset")
        require(abs(prop(sample,"sample_value").x-speeds[name]) < .01
                and abs(prop(sample,"rate_scale")-rates[name]) < .0001, "Wrong speed or cadence: " + name)
        require(not prop(sample,"mirror") and not prop(sample,"use_single_frame_for_blending"), "Unexpected sample policy")
        data[name] = {"speed":prop(sample,"sample_value").x, "rate":prop(sample,"rate_scale")}
    require(set(data) == set(SOURCES), "Incomplete GreatSword gait profile")
    require(ue.Project_RPGEditorUtilities.verify_common_locomotion_blend_space(profile),
            "Serialized runtime interpolation is stale")
    return {"profile": profile.get_path_name(), "source_speeds": source_speeds, "samples": data, "clips": clips}


def main():
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in {"author","clips","profile","verify"}, "Unsupported stage")
    audit()
    if stage in {"author","clips"}:
        clips = author_clips()
    if stage in {"author","profile"}:
        author_profile()
    result = clips if stage == "clips" else verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result,indent=2),encoding="utf-8")
    ue.log("RPG_GREAT_SWORD_LOCOMOTION_PACK_COMPLETE " + stage)


if __name__ == "__main__":
    main()