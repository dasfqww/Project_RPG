"""Author/verify a local eight-direction archer gait profile for target lock.

Only physical private project outputs are saved. The normal Bow profile and
licensed source clips remain untouched. Speed X / actor-relative direction Y.
"""
import json
import math
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (ASSETS, PLAYER_SKELETON, PLAYER, AUDIO, audit, load, prop, require,
    retarget_sequences, gait_speed, foot_contacts, add_footsteps, save, sample_pose, get_position)
from ConfigureBowLocomotionPack import ROOT, DEST as NORMAL_DEST, verify_clips as verify_normal_clips

DEST = NORMAL_DEST + "/Directional"
PROFILE = DEST + "/BS_BowDirectionalPack"
# UE CalculateDirection: positive right, negative left, mirrored seam at +/-180.
DIRECTIONS = {
    -180: ("Back", "B"), -135: ("BackLeft", "B_L45"), -90: ("Left", "F_L90_A"),
    -45: ("FrontLeft", "F_L45"), 0: ("Front", "F"), 45: ("FrontRight", "F_R45"),
    90: ("Right", "F_R90_A"), 135: ("BackRight", "B_R45"), 180: ("Back", "B"),
}
SOURCES = {}
ROOT_CLIPS = {}
for gait in ("Walk", "Run"):
    for angle, (label, suffix) in DIRECTIONS.items():
        if angle in (0, 180):
            continue
        name = "A_Bow" + gait + label
        basename = f"AS_Bow_{gait}_{suffix}"
        SOURCES[name] = f"{gait}/Base/InPlace/{basename}_InPlace"
        ROOT_CLIPS[name] = f"{gait}/Base/{basename}"


def guard():
    value = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(value, "Explicit private project required")
    root = Path(value).absolute()
    require(root == Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute(), "Wrong private project")
    out = root / "Content/LocalRPGAnimations/Bow/Directional"
    require(out.resolve() == out.absolute(), "Refusing linked directional output")


def root_relative(gait, suffix):
    return f"{gait}/Base/AS_Bow_{gait}_{suffix}"


def motion_angle(relative):
    return measure_angle(ROOT + relative)


def measure_angle(path):
    seq = load(path)
    delta = get_position(sample_pose(seq, seq.get_play_length()), "root") - get_position(sample_pose(seq, 0.), "root")
    return math.degrees(math.atan2(delta.y, delta.x))


def angular_error(a, b):
    return abs((a-b+180.) % 360. - 180.)


def source_audit():
    result = {}
    for gait in ("Walk", "Run"):
        forward = motion_angle(root_relative(gait, "F"))
        for angle, (label, suffix) in DIRECTIONS.items():
            if angle == 180:
                continue
            relative = root_relative(gait, suffix)
            actual = (motion_angle(relative)-forward+180.) % 360. - 180.
            require(angular_error(actual, angle) <= 30., f"Authored {gait}/{label} direction differs: {actual:.2f} vs {angle}")
            result[gait+label] = {"angle": actual, "speed": gait_speed(relative, source_root=ROOT)}
    return result


def verify_clips():
    verify_normal_clips()
    return verify_directional_clips(SOURCES, DEST, ROOT)


def verify_directional_clips(sources, destination, source_root):
    result = {}
    for name, relative in sources.items():
        sequence, original = load(destination + "/" + name), load(source_root + relative)
        require(prop(sequence, "skeleton") == load(PLAYER_SKELETON) and not prop(sequence, "enable_root_motion")
                and prop(sequence, "force_root_lock"), "Invalid directional skeleton/root policy: " + name)
        require(sequence.get_play_length() > .1 and abs(sequence.get_play_length()-original.get_play_length()) < .05,
                "Motion duration changed: " + name)
        contacts = {}
        for event in ue.AnimationLibrary.get_animation_notify_events_for_track(sequence, "Footsteps"):
            notify = prop(event, "notify")
            require(isinstance(notify, ue.RPGAnimNotify_Footstep) and prop(notify, "audio_data") == load(AUDIO),
                    "Wrong directional footsteps: " + name)
            contacts[str(prop(notify, "foot_bone"))] = ue.AnimationLibrary.get_anim_notify_event_trigger_time(event)
        require(set(contacts) == {"foot_l", "foot_r"} and len(ue.AnimationLibrary.get_animation_notify_events(sequence)) == 2,
                "Missing or extra directional footstep notify: " + name)
        result[name] = {"source": original.get_path_name(), "seconds": sequence.get_play_length(), "contacts": contacts}
    return result


def author_clips():
    guard()
    require(not any(ASSETS.does_asset_exist(DEST + "/" + name) for name in SOURCES), "Preserve existing directional clips")
    for sequence in retarget_sequences(SOURCES, DEST, source_root=ROOT).values():
        add_footsteps(sequence, foot_contacts(sequence))
        save(sequence)
    return verify_clips()


def expected_samples(audit_data):
    samples = []
    for speed in (0., 160., 400., 560.):
        for angle, (label, _) in DIRECTIONS.items():
            if speed == 0.:
                path, rate = NORMAL_DEST + "/A_BowIdle", 1.
            elif speed == 560. and angle == 0:
                path = NORMAL_DEST + "/A_BowSprint"
                rate = speed / gait_speed("Sprint/Base/A/AS_Bow_Sprint_A_F", source_root=ROOT)
            else:
                gait = "Walk" if speed == 160. else "Run"
                path = NORMAL_DEST + "/A_Bow" + gait if angle == 0 else DEST + "/A_Bow" + gait + label
                rate = speed / audit_data[gait+label]["speed"]
            samples.append((speed, angle, path, rate))
    return samples


def author_profile(audit_data):
    guard()
    verify_clips()
    create_directional_profile(PROFILE, expected_samples(audit_data))


def create_directional_profile(package, grid):
    folder, name = package.rsplit("/", 1)
    require(not ASSETS.does_asset_exist(package), "Preserve existing directional profile")
    factory = ue.BlendSpaceFactoryNew()
    factory.set_editor_property("target_skeleton", load(PLAYER_SKELETON))
    factory.set_editor_property("preview_skeletal_mesh", load(PLAYER + "Manny/SKM_PlayerManny"))
    profile = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.BlendSpace, factory)
    require(profile is not None and profile.get_class() == ue.BlendSpace.static_class(), "Expected regular 2D asset")
    axes = list(prop(profile, "blend_parameters"))
    for axis, name, lo, hi, divisions, wrap in ((axes[0], "GroundSpeed", 0., 560., 7, False),
                                                (axes[1], "Direction", -180., 180., 8, True)):
        axis.set_editor_property("display_name", name)
        axis.set_editor_property("min", lo)
        axis.set_editor_property("max", hi)
        axis.set_editor_property("grid_num", divisions)
        axis.set_editor_property("snap_to_grid", False)
        axis.set_editor_property("wrap_input", wrap)
    profile.set_editor_property("blend_parameters", axes)
    profile.set_editor_property("interpolate_using_grid", False)
    samples = []
    for speed, angle, path, rate in grid:
        sample = ue.BlendSample()
        sample.set_editor_property("animation", load(path))
        sample.set_editor_property("sample_value", ue.Vector(speed, angle, 0.))
        sample.set_editor_property("rate_scale", rate)
        samples.append(sample)
    profile.set_editor_property("sample_data", samples)
    require(ue.Project_RPGEditorUtilities.rebuild_common_locomotion_blend_space(profile), "2D triangulation rebuild failed")
    save(profile)


def verify(audit_data):
    return verify_directional_profile(PROFILE, expected_samples(audit_data), verify_clips(), audit_data)


def verify_directional_profile(package, grid, clips, audit_data):
    profile = load(package)
    require(profile.get_class() == ue.BlendSpace.static_class() and prop(profile, "skeleton") == load(PLAYER_SKELETON), "Invalid directional profile")
    x, y = list(prop(profile, "blend_parameters"))[:2]
    require(abs(prop(x, "min")) < .01 and abs(prop(x, "max")-560.) < .01 and not prop(x, "wrap_input")
            and abs(prop(y, "min")+180.) < .01 and abs(prop(y, "max")-180.) < .01 and prop(y, "wrap_input"), "Wrong directional axes")
    expected = {(speed, angle): (path, rate) for speed, angle, path, rate in grid}
    seen, result = set(), []
    for sample in prop(profile, "sample_data"):
        vector = prop(sample, "sample_value")
        key = (vector.x, vector.y)
        require(key in expected and key not in seen and abs(vector.z) < .01, "Wrong/duplicate directional sample")
        path, rate = expected[key]
        require(prop(sample, "animation") == load(path) and abs(prop(sample, "rate_scale")-rate) < .0001,
                "Wrong directional sample/cadence")
        require(not prop(sample, "mirror") and not prop(sample, "use_single_frame_for_blending"), "Unwanted sampling policy")
        seen.add(key)
        result.append({"speed": vector.x, "direction": vector.y, "animation": path, "rate": prop(sample, "rate_scale")})
    require(seen == set(expected), "Incomplete directional grid")
    require(ue.Project_RPGEditorUtilities.verify_common_locomotion_blend_space(profile), "Invalid serialized 2D weights")
    return {"profile": package, "samples": result, "clips": clips, "source_audit": audit_data}


def main():
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in {"author", "clips", "profile", "verify"}, "Unsupported stage")
    audit()
    audit_data = source_audit()
    if stage in {"author", "clips"}:
        clips = author_clips()
    if stage in {"author", "profile"}:
        author_profile(audit_data)
    result = {"clips": clips, "source_audit": audit_data} if stage == "clips" else verify(audit_data)
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_DIRECTIONAL_PROFILE_COMPLETE " + stage)


if __name__ == "__main__":
    main()
