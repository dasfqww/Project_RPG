"""Build the optional SpearShield combat montages using the owned animation pack.

Run the Python commandlet with RPG_PACK_STAGE=author and RPG_PACK_PRIVATE_ROOT
pointing at an isolated project copy. A separate default run verifies saved assets.
"""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (
    ASSETS, PLAYER_SKELETON, get_position, load, prop, require, retarget_sequences, sample_pose, save,
)

ROOT = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/Spear/"
DEST = "/Game/LocalRPGAnimations/SpearShield/Combat"
NOTIFY = "SpearShieldThrustHit"

# At 30 Hz the parry shields for ten frames before countering. The advancing
# attack keeps its original translation. Its in-place variant has no lunge.
SOURCES = {
    "Guard": "Shield/Idle/AS_Spear_Shield_Block_Idle",
    "Counter": "Shield/Parry/InPlace/AS_Spear_Shield_Parry_2_InPlace",
    "Advance": "Shield/Attack_C/AS_Spear_Shield_Attack_C_2",
    "Flurry": "Shield/Attack_B/InPlace/AS_Spear_Shield_Attack_B_Combo_InPlace",
    "Barrier": "Shield/Idle/InPlace/AS_Spear_Shield_Block_Start_InPlace",
}
# Right hand extension peaks in the respective source clips.
HITS = {"Counter": (17,), "Advance": (16,), "Flurry": (11, 28)}


def set_barrier_hold(track, guard):
    # Bring the shield up, then hold it through the two-second protection window.
    lead = prop(track, "anim_segments")[0]
    hold = lead.copy()
    lead.set_editor_property("anim_play_rate", prop(lead, "anim_end_time") / .3)
    require(hold.import_text("(StartPos=0.3)"), "Cannot place shield hold")
    hold.set_editor_property("anim_reference", guard)
    hold.set_editor_property("anim_end_time", 1.7)
    track.set_editor_property("anim_segments", [lead, hold])


def sequence(role):
    return DEST + "/A_SpearShield" + role


def montage(role):
    return DEST + "/AM_SpearShield" + role


def slot(role):
    return "FullBodySlot" if role == "Advance" else "UpperBodySlot"


def create_montage(role, clip):
    factory = ue.AnimMontageFactory()
    factory.set_editor_property("source_animation", clip)
    factory.set_editor_property("target_skeleton", prop(clip, "skeleton"))
    asset = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        montage(role).rsplit("/", 1)[1], DEST, ue.AnimMontage, factory)
    require(asset is not None, "Could not create " + role)
    tracks = list(prop(asset, "slot_anim_tracks"))
    require(len(tracks) == 1, "Expected a single montage track")
    tracks[0].set_editor_property("slot_name", slot(role))
    if role == "Barrier":
        track = prop(tracks[0], "anim_track")
        set_barrier_hold(track, load(sequence("Guard")))
        tracks[0].set_editor_property("anim_track", track)
    asset.set_editor_property("slot_anim_tracks", tracks)
    if role == "Barrier":
        rate = prop(asset, "data_model_interface").get_frame_rate()
        prop(asset, "controller").set_number_of_frames(ue.FrameNumber(value=round(2 * rate.numerator / rate.denominator)))
    for option, duration in (("blend_in", .08), ("blend_out", .14)):
        blend = prop(asset, option)
        blend.set_editor_property("blend_time", duration)
        asset.set_editor_property(option, blend)
    if role in HITS:
        ue.AnimationLibrary.add_animation_notify_track(asset, "Contact")
        for frame in HITS[role]:
            notify = ue.AnimationLibrary.add_animation_notify_event(
                asset, "Contact", frame / 30., ue.AnimNotify_PlayMontageNotify)
            require(notify, "Could not create " + role + " contact notify")
            notify.set_editor_property("notify_name", NOTIFY)
    save(asset)


def author():
    raw = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(raw, "Set RPG_PACK_PRIVATE_ROOT to the private project")
    root = Path(raw).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    out = root / "Content" / DEST.removeprefix("/Game/")
    require(root == actual and out.resolve() == out.absolute(), "Expected a physical private output folder")
    require(not any(ASSETS.does_asset_exist(p) for role in SOURCES for p in (sequence(role), montage(role))),
            "Refusing to replace existing combat assets")
    clips = retarget_sequences({"A_SpearShield" + r: s for r, s in SOURCES.items()}, DEST, source_root=ROOT)
    for role in SOURCES:
        clip = clips["A_SpearShield" + role]
        if role == "Advance":
            clip.set_editor_property("force_root_lock", False)
            clip.set_editor_property("enable_root_motion", True)
        else:
            # Retargeting can introduce translation even in in-place clips. Bake
            # the same stationary root so the barrier and guard meet in preview
            # as well as in the runtime ABP with forced root lock.
            count = prop(clip, "data_model_interface").get_number_of_frames() + 1
            require(prop(clip, "controller").set_bone_track_keys(
                "root", [ue.Vector()] * count, [ue.Quat(0., 0., 0., 1.)] * count,
                [ue.Vector(1., 1., 1.)] * count, False),
                "Cannot stabilize the root for " + role)
        save(clip)
        create_montage(role, clip)


def verify():
    result = {}
    skeleton = load(PLAYER_SKELETON)
    for role, source in SOURCES.items():
        clip, asset = load(sequence(role)), load(montage(role))
        tracks = prop(asset, "slot_anim_tracks")
        require(prop(clip, "skeleton") == prop(asset, "skeleton") == skeleton
                and prop(clip, "enable_root_motion") == (role == "Advance")
                and prop(clip, "force_root_lock") == (role != "Advance")
                and not ue.AnimationLibrary.get_animation_notify_events(clip), "Invalid sequence " + role)
        require(len(tracks) == 1 and str(prop(tracks[0], "slot_name")) == slot(role)
                and asset.get_first_anim_reference() == clip
                and asset.get_num_sections() == 1 and asset.is_valid_section_name("Default")
                and abs(prop(prop(asset, "blend_in"), "blend_time") - .08) < .001,
                "Invalid montage " + role)
        events = ue.AnimationLibrary.get_animation_notify_events(asset)
        expected = HITS.get(role, [])
        require(len(events) == len(expected), "Unexpected number of " + role + " contact events")
        times = []
        for event, frame in zip(events, expected):
            notify = prop(event, "notify")
            time = ue.AnimationLibrary.get_anim_notify_event_trigger_time(event)
            require(isinstance(notify, ue.AnimNotify_PlayMontageNotify)
                    and str(prop(notify, "notify_name")) == NOTIFY and abs(time - frame / 30.) < .005,
                    "Wrong " + role + " contact event")
            times.append(time)
        result[role] = dict(source=ROOT + source, montage=montage(role), slot=slot(role),
                            seconds=asset.get_play_length(), hits=times)
        if times:
            # Manny faces local +Y. Test each cue against its own strike, not the
            # global maximum of the whole sequence (the flurry has two peaks).
            extensions = []
            for time in times:
                window = [sample_pose(clip, time + i / 30.) for i in range(-3, 4)]
                forward = [(get_position(p, "hand_r") - get_position(p, "pelvis")).y for p in window]
                require(forward[3] > 40. and forward[3] >= max(forward) - 1., "Off-contact cue " + role)
                extensions.append(forward[3])
            result[role]["extension_cm"] = extensions
        segments = prop(prop(tracks[0], "anim_track"), "anim_segments")
        require(len(segments) == (2 if role == "Barrier" else 1), "Unexpected segment count")
        length = 2. if role == "Barrier" else clip.get_play_length()
        require(abs(clip.get_play_length() - load(ROOT + source).get_play_length()) < .01
                and abs(asset.get_play_length() - length) < .01, "Wrong duration " + role)
        if role == "Guard":
            # The ability loops the single Default section while the key is held.
            start, end = sample_pose(clip, 0.), sample_pose(clip, length)
            gap = max((get_position(start, b) - get_position(end, b)).length() for b in ("hand_l", "hand_r", "head"))
            require(gap < 2., "Guard is not seamless")
            result[role]["loop_delta_cm"] = gap
        elif role == "Barrier":
            guard = load(sequence("Guard"))
            require(prop(segments[1], "anim_reference") == guard
                    and abs(prop(segments[1], "start_pos") - .3) < .002
                    and abs(prop(segments[1], "anim_end_time") - 1.7) < .002
                    and abs(prop(segments[1], "anim_play_rate") - 1.) < .002
                    and abs(clip.get_play_length() / prop(segments[0], "anim_play_rate") - .3) < .002,
                    "Wrong shield hold")
            end, start = sample_pose(clip, clip.get_play_length()), sample_pose(guard, 0.)
            gap = max((get_position(end, b) - get_position(start, b)).length() for b in ("hand_l", "hand_r", "head"))
            require(gap < 3., "Abrupt shield raise to hold transition")
            result[role]["entry_delta_cm"] = gap
        elif role == "Advance":
            start = get_position(sample_pose(clip, 0.), "root")
            contact = get_position(sample_pose(clip, times[0]), "root") - start
            end = get_position(sample_pose(clip, length), "root") - start
            require(130. < contact.y < 180. and abs(contact.x) < 30.
                    and 180. < end.y < 240. and abs(end.x) < 10., "Unexpected advance displacement")
            result[role].update(contact_cm=[contact.x, contact.y], travel_cm=[end.x, end.y])
    return result


if __name__ == "__main__":
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in {"verify", "author"}, "Invalid combat motion stage")
    if stage == "author":
        author()
    report = verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("RPG_SPEAR_SHIELD_COMBAT_COMPLETE " + stage)
