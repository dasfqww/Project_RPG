"""Author/verify an optional normal Bow movement profile in a physical private project.

The original pack is read-only. All four clips and the 1D profile are local
licensed derivatives; the public family graph uses the existing native resolver.
Run with RPG_PACK_STAGE=author (or clips/profile) and RPG_PACK_PRIVATE_ROOT.
The default verify stage never saves an asset.
"""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (ASSETS, PLAYER_SKELETON, AUDIO, audit,
    load, prop, require, retarget_sequences, gait_speed, foot_contacts, add_footsteps,
    save, rebuild_common_profile)

ROOT = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/Bow/Movement/"
DEST = "/Game/LocalRPGAnimations/Bow"
PROFILE = DEST + "/BS_BowNormalPack"
FALLBACK = "/Game/Blueprints/Character/Player/Anim/BlendSpace/BS_Unarmed"
SOURCES = {
    "A_BowIdle": "Idle/Idle/AS_Bow_Idle_A",
    "A_BowWalk": "Walk/Base/InPlace/AS_Bow_Walk_F_InPlace",
    "A_BowRun": "Run/Base/InPlace/AS_Bow_Run_F_InPlace",
    "A_BowSprint": "Sprint/Base/A/InPlace/AS_Bow_Sprint_A_F_InPlace",
}
ROOT_CLIPS = {
    "A_BowWalk": "Walk/Base/AS_Bow_Walk_F",
    "A_BowRun": "Run/Base/AS_Bow_Run_F",
    "A_BowSprint": "Sprint/Base/A/AS_Bow_Sprint_A_F",
}


def private_output():
    value = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(value, "Authoring requires an explicit private project")
    root = Path(value).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong private project")
    out = root / "Content/LocalRPGAnimations/Bow"
    require(out.resolve() == out.absolute(), "Refusing linked Bow output")


def verify_clips():
    skeleton = load(PLAYER_SKELETON)
    result = {}
    for name, relative in SOURCES.items():
        sequence, source = load(DEST + "/" + name), load(ROOT + relative)
        require(prop(sequence, "skeleton") == skeleton and not prop(sequence, "enable_root_motion")
                and prop(sequence, "force_root_lock"), "Wrong skeleton or root policy: " + name)
        require(sequence.get_play_length() > .1 and abs(sequence.get_play_length()-source.get_play_length()) < .05,
                "Retargeted duration changed: " + name)
        contacts = {}
        if name in ROOT_CLIPS:
            for event in ue.AnimationLibrary.get_animation_notify_events_for_track(sequence, "Footsteps"):
                notify = prop(event, "notify")
                require(isinstance(notify, ue.RPGAnimNotify_Footstep) and prop(notify, "audio_data") == load(AUDIO),
                        "Wrong footstep behavior: " + name)
                contacts[str(prop(notify, "foot_bone"))] = ue.AnimationLibrary.get_anim_notify_event_trigger_time(event)
            require(set(contacts) == {"foot_l", "foot_r"}, "Missing foot contacts: " + name)
        require(len(ue.AnimationLibrary.get_animation_notify_events(sequence)) == (2 if name in ROOT_CLIPS else 0),
                "Unexpected animation notify: " + name)
        result[name] = {"source": source.get_path_name(), "seconds": sequence.get_play_length(), "contacts": contacts}
    return result


def author_clips():
    private_output()
    require(not any(ASSETS.does_asset_exist(DEST + "/" + name) for name in SOURCES), "Preserve existing Bow clips")
    sequences = retarget_sequences(SOURCES, DEST, source_root=ROOT)
    for name, sequence in sequences.items():
        if name in ROOT_CLIPS:
            add_footsteps(sequence, foot_contacts(sequence))
        save(sequence)
    return verify_clips()


def speeds_and_rates():
    source_speeds = {name: gait_speed(relative, source_root=ROOT) for name, relative in ROOT_CLIPS.items()}
    require(source_speeds["A_BowWalk"] < source_speeds["A_BowRun"] < source_speeds["A_BowSprint"],
            "Expected authored walk < run < sprint")
    speeds = {"A_BowIdle": 0., "A_BowWalk": min(source_speeds["A_BowWalk"], 240.),
              "A_BowRun": 400., "A_BowSprint": 560.}
    rates = {name: speeds[name]/source_speeds[name] if name in source_speeds else 1. for name in SOURCES}
    return source_speeds, speeds, rates


def author_profile():
    private_output()
    verify_clips()
    require(not ASSETS.does_asset_exist(PROFILE), "Preserve existing Bow profile")
    _, speeds, rates = speeds_and_rates()
    candidate = ASSETS.duplicate_asset(FALLBACK, PROFILE)
    require(isinstance(candidate, ue.BlendSpace1D), "Expected a neutral one-dimensional fallback")
    axes = list(prop(candidate, "blend_parameters"))
    require(abs(prop(axes[0], "min")) < .01 and abs(prop(axes[0], "max")-400.) < .01,
            "Existing neutral speed contract changed")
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
            "Wrong Bow profile skeleton or speed axis")
    data = {}
    for sample in prop(profile, "sample_data"):
        sequence = prop(sample, "animation")
        name, value = sequence.get_name(), prop(sample, "sample_value")
        require(name in clips and name not in data and sequence == load(DEST + "/" + name), "Wrong Bow sample")
        require(abs(value.x-speeds[name]) < .01 and abs(value.y) < .01 and abs(value.z) < .01
                and abs(prop(sample, "rate_scale")-rates[name]) < .0001, "Wrong speed or cadence: " + name)
        require(not prop(sample, "mirror") and not prop(sample, "use_single_frame_for_blending"), "Unexpected sample policy")
        data[name] = {"speed": value.x, "rate": prop(sample, "rate_scale")}
    require(set(data) == set(SOURCES), "Incomplete Bow gait profile")
    require(ue.Project_RPGEditorUtilities.verify_common_locomotion_blend_space(profile),
            "Serialized runtime interpolation is stale")
    return {"profile": profile.get_path_name(), "source_speeds": source_speeds, "samples": data, "clips": clips}


def main():
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in {"author", "clips", "profile", "verify"}, "Unsupported stage")
    audit()
    if stage in {"author", "clips"}:
        clips = author_clips()
    if stage in {"author", "profile"}:
        author_profile()
    result = clips if stage == "clips" else verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_LOCOMOTION_PACK_COMPLETE " + stage)


if __name__ == "__main__":
    main()
