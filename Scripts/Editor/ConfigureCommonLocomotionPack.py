"""Build the optional player-compatible common movement pack from owned local assets.

Run in UE 5.8 with RPG_PACK_STAGE=author and RPG_PACK_PRIVATE_ROOT pointing to
an isolated physical project. With no stage, audit the source skeleton/clips only.
RPG_PACK_STAGE=verify reloads the authored local profile without saving anything.
RPG_PACK_STAGE=repair rebuilds serialized interpolation for an existing profile
in the explicitly named physical isolated project, preserving all three samples.
No original pack package, player AnimBP, or existing blendspace is modified.
"""

import json
import math
import os
from pathlib import Path

import unreal as ue


ASSETS = ue.EditorAssetLibrary
PACK = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/"
BASE = PACK + "Anims/Base_Move/"
PLAYER = "/Game/Blueprints/Character/Player/"
SOURCE_SKELETON = PACK + "Model/SKM_Manny_Skeleton"
PLAYER_SKELETON = "/Game/Characters/Packs/StoneGolem/Demo/Characters/Mannequins/Meshes/SK_Mannequin"
DEST = "/Game/LocalRPGAnimations/Common"
PROFILE = DEST + "/BS_UnarmedPack"
AUDIO = "/Game/Audio/Character/Footsteps/DA_PlayerFootstepAudio"
SOURCES = {
    "A_CommonIdle": "Stand_Idle/Idle/AS_Stand_Idle_A_1",
    "A_CommonWalk": "Walk/Base/A/InPlace/AS_Walk_A_F_InPlace",
    "A_CommonRun": "Run/Base/A/InPlace/AS_Run_A_F_InPlace",
}
ROOT_CLIPS = {
    "A_CommonWalk": "Walk/Base/A/AS_Walk_A_F",
    "A_CommonRun": "Run/Base/A/AS_Run_A_F",
}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def load(path):
    value = ASSETS.load_asset(path)
    require(value is not None, "Missing asset: " + path)
    return value


def prop(obj, name):
    return obj.get_editor_property(name)


def save(obj):
    require(ASSETS.save_loaded_asset(obj, only_if_is_dirty=False), "Save failed: " + obj.get_path_name())


def quaternion_error(a, b):
    return abs(1.0 - abs(a.x*b.x + a.y*b.y + a.z*b.z + a.w*b.w))


def audit():
    api = ue.AnimPoseExtensions
    source = load(SOURCE_SKELETON)
    target = load(PLAYER_SKELETON)
    src_pose, dst_pose = api.get_reference_pose(source), api.get_reference_pose(target)
    src_names = [str(n) for n in api.get_bone_names(src_pose)]
    dst_names = [str(n) for n in api.get_bone_names(dst_pose)]
    require(set(src_names) == set(dst_names), "The source and target Manny bone names diverged")
    for space in (ue.AnimPoseSpaces.LOCAL, ue.AnimPoseSpaces.WORLD):
        for bone in src_names:
            a, b = api.get_bone_pose(src_pose, bone, space), api.get_bone_pose(dst_pose, bone, space)
            require((a.translation-b.translation).length() <= .01
                    and quaternion_error(a.rotation, b.rotation) <= .0001
                    and (a.scale3d-b.scale3d).length() <= .0001,
                    "Manny reference pose differs: " + bone + " " + str(space))
    clips = []
    for name, rel in SOURCES.items():
        anim = load(BASE + rel)
        require(prop(anim, "skeleton") == source and not prop(anim, "enable_root_motion"),
                "Expected an in-place source on the pack skeleton: " + rel)
        clips.append({"output": name, "source": anim.get_path_name(), "seconds": anim.get_play_length()})
    return {"bone_count": len(src_names), "same_bone_order": src_names == dst_names,
            "same_local_and_component_reference_pose": True, "clips": clips}


def guard_private_project():
    path_text = os.environ.get("RPG_PACK_PRIVATE_ROOT", "")
    require(path_text, "Authoring requires an explicit isolated project")
    root = Path(path_text).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong isolated project")
    out = root / "Content/LocalRPGAnimations"
    require(out.resolve() == out.absolute(), "Refusing to save through a linked Content folder")
    require(not any(ASSETS.does_asset_exist(DEST + "/" + name) for name in (*SOURCES, "BS_UnarmedPack")),
            "Local pack profile already exists; verify it rather than overwrite it")


def rebuild_common_profile(blend):
    # Property assignment alone does not rebuild UE5's runtime segment data.
    # Exact 1D segments preserve off-grid authored gait speeds.
    def signature():
        return [(prop(s, "animation").get_path_name(), tuple(float(getattr(prop(s, "sample_value"), axis)) for axis in ("x", "y", "z")),
                 float(prop(s, "rate_scale")), bool(prop(s, "mirror")), bool(prop(s, "use_single_frame_for_blending")),
                 int(prop(s, "frame_index_to_sample"))) for s in prop(blend, "sample_data")]
    before = signature()
    axes = list(prop(blend, "blend_parameters"))
    axes[0].set_editor_property("snap_to_grid", False)
    blend.set_editor_property("blend_parameters", axes)
    blend.set_editor_property("interpolate_using_grid", False)
    require(ue.Project_RPGEditorUtilities.rebuild_common_locomotion_blend_space(blend),
            "Could not regenerate exact runtime blend interpolation")
    require(signature() == before, "Resampling must preserve all authored samples and rates")


def repair():
    root = Path(os.environ["RPG_PACK_PRIVATE_ROOT"]).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong private project")
    out = root / "Content/LocalRPGAnimations/Common/BS_UnarmedPack.uasset"
    require(out.resolve() == out.absolute() and out.is_file(), "Expected a physical local base profile")
    verify(check_weights=False)
    blend = load(PROFILE)
    rebuild_common_profile(blend)
    save(blend)


def make_rig(mesh):
    rig = ue.new_object(ue.IKRigDefinition)
    controller = ue.IKRigController.get_controller(rig)
    require(controller.set_skeletal_mesh(mesh), "Could not initialize rig: " + mesh.get_name())
    require(controller.apply_auto_generated_retarget_definition(), "Manny chain generation failed")
    return rig


def retarget_sequences(sources=None, destination=DEST, source_root=BASE):
    sources = SOURCES if sources is None else sources
    source, target = load(PACK + "Model/SKM_Manny"), load(PLAYER + "Manny/SKM_PlayerManny")
    source_rig, target_rig = make_rig(source), make_rig(target)
    retargeter = ue.new_object(ue.IKRetargeter)
    controller = ue.IKRetargeterController.get_controller(retargeter)
    controller.set_ik_rig(ue.RetargetSourceOrTarget.SOURCE, source_rig)
    controller.set_ik_rig(ue.RetargetSourceOrTarget.TARGET, target_rig)
    controller.add_default_ops()
    controller.auto_map_chains(ue.AutoMapChainType.EXACT, True)
    result = {}
    for name, relative in sources.items():
        src = source_root + relative
        inputs = ue.IKRetargetBatchOperationInputs()
        inputs.set_editor_property("assets_to_retarget", [ASSETS.find_asset_data(src)])
        inputs.set_editor_property("source_mesh", source)
        inputs.set_editor_property("target_mesh", target)
        inputs.set_editor_property("ik_retarget_asset", retargeter)
        inputs.set_editor_property("search", src.rsplit("/", 1)[1])
        inputs.set_editor_property("replace", name)
        inputs.set_editor_property("target_path", destination)
        inputs.set_editor_property("include_referenced_assets", False)
        require(len(ue.IKRetargetBatchOperation.run_batch_retarget(inputs)) == 1,
                "Retarget failed: " + name)
        seq = load(destination + "/" + name)
        require(prop(seq, "skeleton") == prop(target, "skeleton"), "Wrong destination skeleton")
        seq.set_editor_property("enable_root_motion", False)
        seq.set_editor_property("force_root_lock", True)
        ue.AnimationLibrary.remove_all_animation_notify_tracks(seq)
        result[name] = seq
    return result


def sample_pose(anim, t):
    return ue.AnimPoseExtensions.get_anim_pose_at_time(anim, t, ue.AnimPoseEvaluationOptions())


def get_position(pose, bone):
    return ue.AnimPoseExtensions.get_bone_pose(pose, bone, ue.AnimPoseSpaces.WORLD).translation


def gait_speed(relative, source_root=BASE):
    moving = load(source_root + relative)
    length = moving.get_play_length()
    delta = get_position(sample_pose(moving, length), "root") - get_position(sample_pose(moving, 0), "root")
    speed = math.hypot(delta.x, delta.y) / length
    require(math.isfinite(speed) and 50 < speed < 1000, "Invalid authored gait speed: " + relative)
    return speed


def foot_contacts(anim):
    length = anim.get_play_length()
    count = max(12, round(length * 60))
    poses = [sample_pose(anim, i*length/count) for i in range(count)]
    contacts = {}
    for bone in ("foot_l", "foot_r"):
        heights = [get_position(p, bone).z for p in poses]
        low, high = min(heights), max(heights)
        require(high-low > 1., "Insufficient foot motion: " + anim.get_name() + " " + bone)
        threshold = low + .15*(high-low)
        crossings = [i for i in range(count) if heights[i] <= threshold < heights[(i-1) % count]]
        require(crossings, "No descending foot contact: " + bone)
        strike = max(crossings, key=lambda i: heights[(i-1) % count]-heights[i])
        contacts[bone] = min(length-.01, max(.01, strike*length/count))
    return contacts


def add_footsteps(seq, contacts):
    lib = ue.AnimationLibrary
    data = load(AUDIO)
    lib.add_animation_notify_track(seq, "Footsteps")
    for bone, time in contacts.items():
        notify = lib.add_animation_notify_event(seq, "Footsteps", time, ue.RPGAnimNotify_Footstep)
        require(notify is not None, "Footstep notify creation failed")
        notify.set_editor_property("foot_bone", bone)
        notify.set_editor_property("audio_data", data)


def author():
    guard_private_project()
    sequences = retarget_sequences()
    source_speeds = {name: gait_speed(rel) for name, rel in ROOT_CLIPS.items()}
    require(source_speeds["A_CommonWalk"] < source_speeds["A_CommonRun"], "Authored walk must be slower than run")
    for name, seq in sequences.items():
        if name in ROOT_CLIPS:
            add_footsteps(seq, foot_contacts(seq))
        save(seq)
    blend = ASSETS.duplicate_asset(PLAYER + "Anim/BlendSpace/BS_Unarmed", PROFILE)
    require(isinstance(blend, ue.BlendSpace1D), "Expected a one-dimensional existing baseline")
    # Keep the existing movement presentation range; scale the authored cadence to
    # the actual player speed rather than changing CharacterMovement or its caps.
    axes = list(prop(blend, "blend_parameters"))
    run_speed = max(prop(s, "sample_value").x for s in prop(blend, "sample_data"))
    require(float(prop(axes[0], "min")) <= 0 < run_speed <= float(prop(axes[0], "max")),
            "Invalid baseline speed axis")
    walk_speed = min(source_speeds["A_CommonWalk"], run_speed * .60)
    speeds = {"A_CommonIdle": 0., "A_CommonWalk": walk_speed, "A_CommonRun": run_speed}
    ue.log("RPG_PACK_GAIT_SPEEDS " + json.dumps({"source": source_speeds, "samples": speeds}))
    samples = []
    for name, seq in sequences.items():
        sample = ue.BlendSample()
        sample.set_editor_property("animation", seq)
        sample.set_editor_property("sample_value", ue.Vector(speeds[name], 0, 0))
        if name in source_speeds:
            sample.set_editor_property("rate_scale", speeds[name] / source_speeds[name])
        samples.append(sample)
    blend.set_editor_property("sample_data", samples)
    rebuild_common_profile(blend)
    save(blend)


def verify(check_weights=True):
    skeleton = load(PLAYER_SKELETON)
    blend = load(PROFILE)
    require(isinstance(blend, ue.BlendSpace1D) and prop(blend, "skeleton") == skeleton,
            "Local profile does not use the player skeleton")
    samples = []
    for s in prop(blend, "sample_data"):
        anim = prop(s, "animation")
        require(anim.get_name() in SOURCES and prop(anim, "skeleton") == skeleton,
                "Unknown or incompatible sample")
        require(not prop(anim, "enable_root_motion") and prop(anim, "force_root_lock"),
                "Locomotion must not move the actor through root motion")
        contacts = {}
        if anim.get_name() in ROOT_CLIPS:
            for e in ue.AnimationLibrary.get_animation_notify_events_for_track(anim, "Footsteps"):
                n = prop(e, "notify")
                require(isinstance(n, ue.RPGAnimNotify_Footstep) and prop(n, "audio_data") == load(AUDIO),
                        "Missing existing surface-footstep behavior")
                contacts[str(prop(n, "foot_bone"))] = ue.AnimationLibrary.get_anim_notify_event_trigger_time(e)
            require(set(contacts) == {"foot_l", "foot_r"}, "Incorrect contact count")
        samples.append({"animation": anim.get_name(), "speed": prop(s, "sample_value").x,
                        "rate_scale": prop(s, "rate_scale"),
                        "contacts": contacts})
    require(len(samples) == 3 and {item["animation"] for item in samples} == set(SOURCES), "Missing common gait")
    require(samples[0]["speed"] == 0 and samples[0]["speed"] < samples[1]["speed"] < samples[2]["speed"],
            "Invalid gait sample positions")
    if check_weights:
        require(ue.Project_RPGEditorUtilities.verify_common_locomotion_blend_space(blend),
                "Serialized blend segments are stale; use the isolated repair stage")
    return {"profile": blend.get_path_name(), "samples": samples}


def main():
    result = audit()
    stage = os.environ.get("RPG_PACK_STAGE", "audit")
    require(stage in {"audit", "author", "verify", "repair"}, "Unknown RPG_PACK_STAGE")
    if stage == "author":
        author()
    if stage == "repair":
        repair()
    if stage in {"author", "verify", "repair"}:
        result["profile"] = verify()
    proof = os.environ.get("RPG_PACK_PROOF")
    if proof:
        Path(proof).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_COMMON_LOCOMOTION_PACK_COMPLETE " + stage)


if __name__ == "__main__":
    main()
