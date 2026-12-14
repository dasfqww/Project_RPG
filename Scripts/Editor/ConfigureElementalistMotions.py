"""Build Elementalist staff movement and Fire Bolt from the owned animation pack.

Use RPG_PACK_STAGE=clips then profile with RPG_PACK_PRIVATE_ROOT set to a
physical copy. The default verify stage reopens assets without saving them.
"""
import json
import math
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (
    ASSETS, AUDIO, PLAYER_SKELETON, add_footsteps, foot_contacts, gait_speed, get_position, load, prop,
    rebuild_common_profile, require, retarget_sequences, sample_pose, save,
)

ROOT = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/"
DEST = "/Game/LocalRPGAnimations/Elementalist"
PROFILE = DEST + "/BS_ElementalistNormalPack"
FALLBACK = "/Game/Blueprints/Character/Player/Anim/BlendSpace/BS_Unarmed"
ATTACK = DEST + "/Attack"
FIRE = ATTACK + "/A_FireBolt"
MONTAGE = ATTACK + "/AM_FireBolt"
IDLE, WALK, RUN, SPRINT = ("A_Elementalist" + name for name in ("Idle", "Walk", "Run", "Sprint"))
SOURCES = {
    IDLE: "Spear/Movement/Idle/Idle/AS_Sphere_Stand_Idle_B_5",
    WALK: "Spear/Movement/Walk/Base/D/InPlace/AS_Sphere_Walk_D_F_InPlace",
    RUN: "Spear/Movement/Jogging/Base/D/InPlace/AS_Sphere_Jogging_D_F_InPlace",
    SPRINT: "Spear/Movement/Run/Base/D/InPlace/AS_Sphere_Run_D_F_InPlace",
}
SPELL = "Magic/InPlace/AS_Magic_Attack_7_InPlace"
RELEASE = 9. / 30.  # Maximum forward left-hand reach relative to the pelvis.


def guard(paths):
    value = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(value, "Authoring requires an explicit private project")
    root = Path(value).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    for path in paths:
        file = root / "Content" / (path.removeprefix("/Game/") + ".uasset")
        require(actual == root and file.resolve() == file.absolute() and not file.exists()
                and not ASSETS.does_asset_exist(path), "Refusing to overwrite or follow a link: " + path)


def hold_staff(clip, idle):
    # Keep the cast's left hand and torso. Rebase the right clavicle against
    # the animated chest so the staff follows the shoulder without swinging
    # through the casting hand. Copy the grip including all finger tracks.
    frames = prop(clip, "data_model_interface").get_number_of_frames()
    times = [clip.get_play_length() * i / frames for i in range(frames + 1)]
    source = [sample_pose(idle, t) for t in times]
    bone = ue.AnimPoseExtensions.get_bone_pose
    world, local = ue.AnimPoseSpaces.WORLD, ue.AnimPoseSpaces.LOCAL
    shoulders = [bone(sample_pose(clip, t), "clavicle_r", local).rotation
                 * bone(sample_pose(clip, t), "clavicle_r", world).rotation.inversed()
                 * bone(p, "clavicle_r", world).rotation for p, t in zip(source, times)]
    controller = prop(clip, "controller")
    arm = ("clavicle", "upperarm", "lowerarm", "hand", "thumb", "index", "middle", "ring", "pinky")
    tracks = [str(b) for b in ue.AnimationLibrary.get_animation_track_names(clip)
              if str(b).endswith("_r") and str(b).startswith(arm)]
    require({"clavicle_r", "upperarm_r", "lowerarm_r", "hand_r"}.issubset(tracks), "Unexpected arm skeleton")
    controller.open_bracket("Preserve the Elementalist staff grip", False)
    try:
        for name in tracks:
            values = [bone(p, name, local) for p in source]
            rotations = shoulders if name == "clavicle_r" else [v.rotation for v in values]
            require(controller.set_bone_track_keys(name, [v.translation for v in values], rotations,
                                                   [v.scale3d for v in values], False), "Cannot bake " + name)
    finally:
        controller.close_bracket(False)


def author_clips():
    guard([DEST + "/" + name for name in SOURCES] + [FIRE, MONTAGE])
    clips = retarget_sequences(SOURCES, DEST, ROOT)
    for name, clip in clips.items():
        if name != IDLE:
            add_footsteps(clip, foot_contacts(clip))
        save(clip)
    cast = retarget_sequences({"A_FireBolt": SPELL}, ATTACK, ROOT)["A_FireBolt"]
    hold_staff(cast, clips[IDLE])
    save(cast)
    factory = ue.AnimMontageFactory()
    factory.set_editor_property("source_animation", cast)
    factory.set_editor_property("target_skeleton", prop(cast, "skeleton"))
    montage = ue.AssetToolsHelpers.get_asset_tools().create_asset("AM_FireBolt", ATTACK, ue.AnimMontage, factory)
    require(montage, "Could not create Fire Bolt montage")
    tracks = list(prop(montage, "slot_anim_tracks"))
    tracks[0].set_editor_property("slot_name", "UpperBodySlot")
    montage.set_editor_property("slot_anim_tracks", tracks)
    blend = prop(montage, "blend_in")
    blend.set_editor_property("blend_time", .1)
    montage.set_editor_property("blend_in", blend)
    ue.AnimationLibrary.add_animation_notify_track(montage, "Release")
    notify = ue.AnimationLibrary.add_animation_notify_event(
        montage, "Release", RELEASE, ue.AnimNotify_PlayMontageNotify)
    require(notify, "Could not add release event")
    notify.set_editor_property("notify_name", "FireBoltRelease")
    save(montage)


def verify_clips():
    result = {}
    skeleton = load(PLAYER_SKELETON)
    for path, relative in [(DEST + "/" + n, v) for n, v in SOURCES.items()] + [(FIRE, SPELL)]:
        clip, source = load(path), load(ROOT + relative)
        require(prop(clip, "skeleton") == skeleton and prop(clip, "force_root_lock")
                and not prop(clip, "enable_root_motion")
                and abs(clip.get_play_length() - source.get_play_length()) < .01, "Wrong retarget " + path)
        moving = clip.get_name() in (WALK, RUN, SPRINT)
        events = ue.AnimationLibrary.get_animation_notify_events(clip)
        require(len(events) == (2 if moving else 0), "Unexpected notifications " + path)
        contacts = {}
        for event in events:
            notify = prop(event, "notify")
            require(isinstance(notify, ue.RPGAnimNotify_Footstep) and prop(notify, "audio_data") == load(AUDIO),
                    "Wrong footstep " + path)
            contacts[str(prop(notify, "foot_bone"))] = ue.AnimationLibrary.get_anim_notify_event_trigger_time(event)
        require(not moving or set(contacts) == {"foot_l", "foot_r"}, "Invalid foot contacts")
        result[clip.get_name()] = dict(source=relative, seconds=clip.get_play_length(), contacts=contacts)
    clip, montage = load(FIRE), load(MONTAGE)
    tracks = prop(montage, "slot_anim_tracks")
    require(prop(montage, "skeleton") == skeleton and len(tracks) == 1
            and str(prop(tracks[0], "slot_name")) == "UpperBodySlot"
            and montage.get_first_anim_reference() == clip
            and abs(clip.get_play_length() - montage.get_play_length()) < .01, "Invalid Fire Bolt montage")
    events = ue.AnimationLibrary.get_animation_notify_events(montage)
    require(len(events) == 1, "Expected exactly one Fire Bolt cue")
    notify = prop(events[0], "notify")
    time = ue.AnimationLibrary.get_anim_notify_event_trigger_time(events[0])
    require(isinstance(notify, ue.AnimNotify_PlayMontageNotify)
            and str(prop(notify, "notify_name")) == "FireBoltRelease"
            and abs(time - RELEASE) < .005, "Invalid release cue")
    poses = [sample_pose(clip, min(i / 30., clip.get_play_length()))
             for i in range(round(clip.get_play_length() * 30) + 1)]
    left = [(get_position(p, "hand_l") - get_position(p, "pelvis")).y for p in poses]
    right = [(get_position(p, "hand_r") - get_position(p, "pelvis")) for p in poses]
    require(left[round(time * 30)] > 50. and max(left) - left[round(time * 30)] < 1., "Early or late release")
    require(max(p.x for p in right) < -10. and min(p.z for p in right) > 30., "Lost staff stance")
    idle = load(DEST + "/" + IDLE)
    angle = 0.
    for i, pose in enumerate(poses):
        # The staff is long enough that even a small wrist error moves its tip.
        bone = ue.AnimPoseExtensions.get_bone_pose
        a = bone(pose, "hand_r", ue.AnimPoseSpaces.WORLD).rotation
        b = bone(sample_pose(idle, i / 30.), "hand_r", ue.AnimPoseSpaces.WORLD).rotation
        dot = abs(a.x*b.x + a.y*b.y + a.z*b.z + a.w*b.w)
        angle = max(angle, math.degrees(2. * math.acos(min(1., dot))))
    require(angle < 5., "Staff wrist no longer follows the authored grip")
    result["AM_FireBolt"] = dict(seconds=montage.get_play_length(), release=time, left_peak_cm=max(left),
                                  right_max_x=max(p.x for p in right), right_min_z=min(p.z for p in right),
                                  staff_wrist_error_deg=angle)
    return result


def profile_data():
    raw = {name: gait_speed(path.replace("InPlace/", "").removesuffix("_InPlace"), ROOT)
           for name, path in SOURCES.items() if name != IDLE}
    require(raw[WALK] < raw[RUN] < raw[SPRINT], "Unexpected source gait speeds")
    speeds = {IDLE: 0., WALK: min(raw[WALK], 240.), RUN: 400., SPRINT: 560.}
    rates = {name: speeds[name] / raw[name] if name in raw else 1. for name in SOURCES}
    return raw, speeds, rates


def author_profile():
    guard([PROFILE])
    _, speeds, rates = profile_data()
    blend = ASSETS.duplicate_asset(FALLBACK, PROFILE)
    require(isinstance(blend, ue.BlendSpace1D), "Expected neutral 1D profile")
    axes = list(prop(blend, "blend_parameters"))
    require(abs(prop(axes[0], "min")) < .01 and abs(prop(axes[0], "max") - 400.) < .01,
            "Neutral speed axis changed")
    axes[0].set_editor_property("max", speeds[SPRINT])
    blend.set_editor_property("blend_parameters", axes)
    data = []
    for name in SOURCES:
        item = ue.BlendSample()
        item.set_editor_property("animation", load(DEST + "/" + name))
        item.set_editor_property("sample_value", ue.Vector(speeds[name], 0., 0.))
        item.set_editor_property("rate_scale", rates[name])
        data.append(item)
    blend.set_editor_property("sample_data", data)
    rebuild_common_profile(blend)
    save(blend)


def verify_profile():
    blend = load(PROFILE)
    raw, speeds, rates = profile_data()
    axis = prop(blend, "blend_parameters")[0]
    require(isinstance(blend, ue.BlendSpace1D) and prop(blend, "skeleton") == load(PLAYER_SKELETON)
            and abs(prop(axis, "min")) < .01 and abs(prop(axis, "max") - speeds[SPRINT]) < .01
            and not prop(axis, "wrap_input"), "Wrong Elementalist profile axis")
    seen = set()
    for item in prop(blend, "sample_data"):
        clip, point = prop(item, "animation"), prop(item, "sample_value")
        name = clip.get_name()
        require(name in SOURCES and name not in seen and clip == load(DEST + "/" + name)
                and abs(point.x - speeds[name]) < .01 and abs(point.y) < .01 and abs(point.z) < .01
                and abs(prop(item, "rate_scale") - rates[name]) < .0001 and not prop(item, "mirror")
                and not prop(item, "use_single_frame_for_blending"), "Invalid Elementalist gait")
        seen.add(name)
    require(seen == set(SOURCES) and ue.Project_RPGEditorUtilities.verify_common_locomotion_blend_space(blend),
            "Missing Elementalist clips or stale runtime interpolation")
    return dict(path=PROFILE, raw_speeds=raw, speeds=speeds, rates=rates)


if __name__ == "__main__":
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in {"clips", "profile", "author", "verify"}, "Unknown authoring stage")
    if stage in {"author", "clips"}:
        author_clips()
    result = verify_clips()
    if stage in {"author", "profile"}:
        author_profile()
    if stage != "clips":
        result["profile"] = verify_profile()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_ELEMENTALIST_MOTION_COMPLETE " + stage)
