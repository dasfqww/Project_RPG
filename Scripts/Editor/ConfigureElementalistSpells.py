"""RPG_PACK_STAGE=author writes optional casts to a private copy. Verify is read only."""
import json
import math
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (
    PLAYER_SKELETON, audit, get_position, load, prop, require, retarget_sequences, sample_pose, save,
)
from ConfigureBowRetreatShot import create_asset
from ConfigureElementalistMotions import ATTACK, DEST, IDLE, ROOT, guard, hold_staff
from ConfigureSpearShieldEquipment import palm

# Pack clip, release frame at 30 fps, reach axis and minimum distance from pelvis (cm).
# Frost sweeps out to the left, Fire descends from overhead, Ice extends straight ahead.
SPELLS = {
    "FrostWave": (9, 25, "x", 60.),
    "FireZone": (2, 31, "y", 75.),
    "IceSpear": (14, 17, "y", 75.),
}
ICE_END = 38  # Fade out after the thrust and before the second cast.


def source(number):
    return f"Magic/InPlace/AS_Magic_Attack_{number}_InPlace"


def lean_staff(clip, start, peak, end, degrees):
    # Tilt the staff forward while crouching. Keep the wrist position and finger grip.
    frames = prop(clip, "data_model_interface").get_number_of_frames()
    wrists, rotations = [], []
    for i in range(frames + 1):
        pose = sample_pose(clip, clip.get_play_length() * i / frames)
        wrist = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_r", ue.AnimPoseSpaces.LOCAL)
        world = ue.AnimPoseExtensions.get_bone_pose(pose, "hand_r", ue.AnimPoseSpaces.WORLD).rotation
        t = max(0., min((i - start) / (peak - start), (end - i) / (end - peak)))
        half = math.radians(-degrees) * .25 * (1. - math.cos(math.pi * t))
        delta = ue.Quat(math.sin(half), 0., 0., math.cos(half))
        wrists.append(wrist)
        rotations.append(wrist.rotation * world.inversed() * delta * world)
    require(prop(clip, "controller").set_bone_track_keys("hand_r", [v.translation for v in wrists],
            rotations, [v.scale3d for v in wrists], False), "Staff tilt failed")


def staff_clearance(poses):
    # The training staff extends 131 cm below and 55 cm above the idle grip.
    def wrist(p):
        return ue.AnimPoseExtensions.get_bone_pose(p, "hand_r", ue.AnimPoseSpaces.WORLD)

    idle = sample_pose(load(DEST + "/" + IDLE), 0.)
    points = [ue.MathLibrary.inverse_transform_location(wrist(idle), palm(idle, "r") + ue.Vector(0, 0, z))
              for z in (-131., 55.)]
    return min(ue.MathLibrary.transform_location(wrist(pose), point).z for pose in poses for point in points)


def author():
    guard([ATTACK + prefix + name for name in SPELLS for prefix in ("/A_", "/AM_")])
    idle = load(DEST + "/" + IDLE)
    sources = {"A_" + name: source(info[0]) for name, info in SPELLS.items()}
    casts = retarget_sequences(sources, ATTACK, ROOT)
    for name, (_, frame, _, _) in SPELLS.items():
        clip = casts["A_" + name]
        if name == "IceSpear":
            frames = prop(clip, "data_model_interface").get_number_of_frames()
            require(frames > ICE_END and abs(frames / clip.get_play_length() - 30.) < .01, "Unexpected ice clock")
            prop(clip, "controller").resize_number_of_frames(
                ue.FrameNumber(ICE_END), ue.FrameNumber(ICE_END), ue.FrameNumber(frames), False)
        hold_staff(clip, idle)
        if name == "FrostWave":
            lean_staff(clip, 16, 30, 46, 29.)
        elif name == "FireZone":
            lean_staff(clip, 19, 32, 49, 26.)
        save(clip)
        factory = ue.AnimMontageFactory()
        factory.set_editor_property("source_animation", clip)
        factory.set_editor_property("target_skeleton", prop(clip, "skeleton"))
        montage = create_asset(ATTACK + "/AM_" + name, ue.AnimMontage, factory)
        tracks = list(prop(montage, "slot_anim_tracks"))
        tracks[0].set_editor_property("slot_name", "UpperBodySlot")
        montage.set_editor_property("slot_anim_tracks", tracks)
        blend = prop(montage, "blend_in")
        blend.set_editor_property("blend_time", .1)
        montage.set_editor_property("blend_in", blend)
        ue.AnimationLibrary.add_animation_notify_track(montage, "Release")
        notify = ue.AnimationLibrary.add_animation_notify_event(
            montage, "Release", frame / 30., ue.AnimNotify_PlayMontageNotify)
        require(notify, "Missing release " + name)
        notify.set_editor_property("notify_name", name + "Release")
        save(montage)


def verify():
    result = {}
    for name, (number, frame, axis, distance) in SPELLS.items():
        clip = load(ATTACK + "/A_" + name)
        montage = load(ATTACK + "/AM_" + name)
        length = ICE_END / 30. if name == "IceSpear" else load(ROOT + source(number)).get_play_length()
        tracks = prop(montage, "slot_anim_tracks")
        require(len(tracks) == 1 and str(prop(tracks[0], "slot_name")) == "UpperBodySlot"
                and montage.get_first_anim_reference() == clip and prop(clip, "force_root_lock")
                and not prop(clip, "enable_root_motion") and not ue.AnimationLibrary.get_animation_notify_events(clip)
                and all(prop(asset, "skeleton") == load(PLAYER_SKELETON)
                        and abs(asset.get_play_length() - length) < .005 for asset in (clip, montage)),
                "Invalid cast " + name)
        events = ue.AnimationLibrary.get_animation_notify_events(montage)
        require(len(events) == 1, "Expected one cue for " + name)
        notify = prop(events[0], "notify")
        release = ue.AnimationLibrary.get_anim_notify_event_trigger_time(events[0])
        require(isinstance(notify, ue.AnimNotify_PlayMontageNotify)
                and str(prop(notify, "notify_name")) == name + "Release"
                and abs(release - frame / 30.) < .005, "Wrong release for " + name)
        poses = [sample_pose(clip, i / 30.) for i in range(round(length * 30.) + 1)]
        reach = [getattr(get_position(p, "hand_l") - get_position(p, "pelvis"), axis) for p in poses]
        require(reach[frame] > distance and max(reach) - reach[frame] < 1.5, "Misaligned release for " + name)
        hands = [get_position(p, "hand_r") - get_position(p, "pelvis") for p in poses]
        require(max(v.x for v in hands) < -10. and min(v.z for v in hands) > 30., "Lost grip " + name)
        clearance = staff_clearance(poses)
        require(clearance > 1., "Staff intersects ground " + name)
        result[name] = dict(source=source(number), release=release, seconds=length, clearance_cm=clearance,
                            reach_cm=reach[frame], peak_cm=max(reach), right_min_z_cm=min(v.z for v in hands))
    return result


def main():
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in ("author", "verify"), "Unknown stage")
    audit()
    if stage == "author":
        author()
    result = verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_ELEMENTALIST_SPELLS_COMPLETE " + stage)


if __name__ == "__main__":
    main()
