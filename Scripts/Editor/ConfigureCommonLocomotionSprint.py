"""Create a local 1D high-speed extension without modifying the base profile.

With no stage this reloads and verifies the authored extension. Authoring is
permitted only in an explicitly named physical isolated project.
"""
import json
import math
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (ASSETS, PROFILE, PLAYER_SKELETON, AUDIO,
    audit, verify as verify_base, load, prop, require, retarget_sequences, gait_speed,
    foot_contacts, add_footsteps, save, rebuild_common_profile, repair as repair_base)


DEST = "/Game/LocalRPGAnimations/Common/Sprint"
EXTENDED = DEST + "/BS_UnarmedPackSprint"
SOURCES = {"A_CommonSprint": "Sprint/Base/A/InPlace/AS_Sprint_A_F_InPlace"}
ROOT_CLIP = "Sprint/Base/A/AS_Sprint_A_F"
# Existing player movement: 400 cm/s * RPGPlayerSpeed::MaxScale (1.4).
SPRINT_SPEED = 560.0


def private_output():
    root = Path(os.environ["RPG_PACK_PRIVATE_ROOT"]).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong private project")
    out = root / "Content/LocalRPGAnimations/Common/Sprint"
    require(out.resolve() == out.absolute(), "Refusing a linked output")
    return out


def guard():
    private_output()
    require(not ASSETS.does_asset_exist(EXTENDED) and not ASSETS.does_asset_exist(DEST + "/A_CommonSprint"),
            "Preserve existing authored sprint assets")


def sample_key(s):
    value = prop(s, "sample_value")
    return (prop(s, "animation").get_path_name(), float(value.x), float(value.y), float(value.z),
            float(prop(s, "rate_scale")), bool(prop(s, "mirror")), bool(prop(s, "use_single_frame_for_blending")),
            int(prop(s, "frame_index_to_sample")))


def author():
    guard()
    verify_base()
    base = load(PROFILE)
    source_speed = gait_speed(ROOT_CLIP)
    seq = retarget_sequences(SOURCES, DEST)["A_CommonSprint"]
    add_footsteps(seq, foot_contacts(seq))
    save(seq)
    candidate = ASSETS.duplicate_asset(PROFILE, EXTENDED)
    require(isinstance(candidate, ue.BlendSpace1D), "Expected 1D common gait profile")
    axes = list(prop(candidate, "blend_parameters"))
    require(float(prop(axes[0], "max")) < SPRINT_SPEED, "Sprint range must extend the baseline")
    axes[0].set_editor_property("max", SPRINT_SPEED)
    axes[0].set_editor_property("snap_to_grid", False)
    candidate.set_editor_property("blend_parameters", axes)
    samples = list(prop(base, "sample_data"))
    sprint = ue.BlendSample()
    sprint.set_editor_property("animation", seq)
    sprint.set_editor_property("sample_value", ue.Vector(SPRINT_SPEED, 0, 0))
    sprint.set_editor_property("rate_scale", SPRINT_SPEED / source_speed)
    samples.append(sprint)
    candidate.set_editor_property("sample_data", samples)
    rebuild_common_profile(candidate)
    save(candidate)


def repair():
    out = private_output()
    require((out / "BS_UnarmedPackSprint.uasset").is_file(), "Missing physical sprint profile")
    verify(check_weights=False)  # Check all authored samples/cadence before migrating data.
    repair_base()
    candidate = load(EXTENDED)
    rebuild_common_profile(candidate)
    save(candidate)


def verify(check_weights=True):
    baseline = verify_base(check_weights=check_weights)
    base, candidate = load(PROFILE), load(EXTENDED)
    seq = load(DEST + "/A_CommonSprint")
    skeleton = load(PLAYER_SKELETON)
    require(isinstance(candidate, ue.BlendSpace1D) and prop(candidate, "skeleton") == skeleton,
            "Wrong extended profile type or skeleton")
    require(prop(seq, "skeleton") == skeleton and not prop(seq, "enable_root_motion") and prop(seq, "force_root_lock"),
            "Sprint must be player-compatible and in-place")
    base_axis, axis = prop(base, "blend_parameters")[0], prop(candidate, "blend_parameters")[0]
    require(float(prop(axis, "min")) == float(prop(base_axis, "min")) and abs(float(prop(axis, "max")) - SPRINT_SPEED) < .01
            and not prop(axis, "wrap_input"), "Unexpected extended speed axis")
    previous = sorted((sample_key(s) for s in prop(base, "sample_data")), key=lambda x: x[1])
    samples = sorted((sample_key(s) for s in prop(candidate, "sample_data")), key=lambda x: x[1])
    require(len(samples) == 4 and samples[:3] == previous, "Existing gait samples or rates changed")
    sprint = samples[3]
    source_speed = gait_speed(ROOT_CLIP)
    require(sprint[0] == seq.get_path_name() and abs(sprint[1] - SPRINT_SPEED) < .01 and
            math.isclose(sprint[4] * source_speed, SPRINT_SPEED, rel_tol=.001), "Sprint cadence or sample speed mismatch")
    contacts = {}
    for e in ue.AnimationLibrary.get_animation_notify_events_for_track(seq, "Footsteps"):
        n = prop(e, "notify")
        require(isinstance(n, ue.RPGAnimNotify_Footstep) and prop(n, "audio_data") == load(AUDIO),
                "Sprint is missing existing surface footstep behavior")
        contacts[str(prop(n, "foot_bone"))] = ue.AnimationLibrary.get_anim_notify_event_trigger_time(e)
    require(set(contacts) == {"foot_l", "foot_r"}, "Sprint must have one contact per foot")
    if check_weights:
        require(ue.Project_RPGEditorUtilities.verify_common_locomotion_blend_space(candidate),
                "Serialized sprint blend segments are stale; use isolated repair")
    return {"profile": candidate.get_path_name(), "original": baseline, "axis_max": SPRINT_SPEED,
            "source_speed": source_speed, "sprint_rate": sprint[4], "contacts": contacts, "samples": samples}


def main():
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in {"author", "verify", "repair"}, "Unsupported stage")
    audit()
    if stage == "author":
        author()
    if stage == "repair":
        repair()
    result = verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_UNARMED_SPRINT_PROFILE_COMPLETE " + stage)


if __name__ == "__main__":
    main()
