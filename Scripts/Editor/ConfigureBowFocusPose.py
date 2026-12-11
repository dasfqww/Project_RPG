"""Author or verify the local upper-body presentation for the Bow focus identity."""
import json
import math
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import ASSETS, PLAYER_SKELETON, load, prop, require, retarget_sequences, save, sample_pose, get_position
from ConfigureBowBasicShot import ROOT, guard, slot_name

DEST = "/Game/LocalRPGAnimations/Bow/Aim"
INTRO = "A_BowFocusEnter"
HOLD = "A_BowFocusHold"
MONTAGE = DEST + "/AM_BowFocusAim"
SOURCES = {INTRO: "Attack_A/AS_Bow_Attack_A_1_Start", HOLD: "Attack_A/AS_Bow_Attack_A_1_Aim"}
# Gameplay owns cancellation and timeout. Cover the one second preparation plus six second ready window.
PRESENTATION_SECONDS = 8.0
PREPARATION_SECONDS = 1.0
HAND_BONES = ("hand_l", "hand_r", "middle_01_l", "middle_01_r")


def verify():
    enter, hold = [load(DEST + "/" + name) for name in (INTRO, HOLD)]
    montage = load(MONTAGE)
    skeleton = load(PLAYER_SKELETON)
    for name, sequence in ((INTRO, enter), (HOLD, hold)):
        require(prop(sequence, "skeleton") == skeleton and not prop(sequence, "enable_root_motion")
                and prop(sequence, "force_root_lock") and not ue.AnimationLibrary.get_animation_notify_events(sequence)
                and abs(sequence.get_play_length() - load(ROOT + SOURCES[name]).get_play_length()) < .01,
                "Invalid focus pose " + name)
    tracks = prop(montage, "slot_anim_tracks")
    require(len(tracks) == 1 and prop(tracks[0], "slot_name") == slot_name(), "Incorrect focus slot")
    segments = prop(prop(tracks[0], "anim_track"), "anim_segments")
    require(len(segments) == 2 and prop(segments[0], "anim_reference") == enter
            and prop(segments[1], "anim_reference") == hold
            and abs(prop(segments[1], "start_pos") - PREPARATION_SECONDS) < .002
            and montage.get_play_length() >= PRESENTATION_SECONDS - .02
            and not ue.AnimationLibrary.get_animation_notify_events(montage), "Invalid aim montage")
    last = sample_pose(enter, enter.get_play_length())
    first = sample_pose(hold, 0.)
    loop_end = sample_pose(hold, hold.get_play_length())
    bones = ("hand_l", "hand_r", "head")
    def max_delta(a, b):
        return max((get_position(a, bone)-get_position(b, bone)).length() for bone in bones)
    entry_delta, loop_delta = max_delta(last, first), max_delta(first, loop_end)
    require(entry_delta < 4.0 and loop_delta < 4.0, "Discontinuous aim poses")
    # A release-and-redraw clip can return to this same endpoint. Inspect the finger and hand paths throughout.
    duration = hold.get_play_length()
    intervals = max(2, math.ceil(duration * 60))
    drift = {bone: 0.0 for bone in HAND_BONES}
    for index in range(1, intervals + 1):
        pose = sample_pose(hold, duration * index / intervals)
        for bone in HAND_BONES:
            drift[bone] = max(drift[bone], (get_position(pose, bone) - get_position(first, bone)).length())
    require(max(drift.values()) < 4.0, f"Focus hold moves out of the drawn pose: {drift}")
    return dict(montage=MONTAGE, slot=str(slot_name()), intro=enter.get_play_length(), hold=hold.get_play_length(),
                repetitions=prop(segments[1], "looping_count"), length=montage.get_play_length(),
                entry_delta_cm=entry_delta, loop_delta_cm=loop_delta, samples=intervals + 1, hand_drift_cm=drift)


def author():
    paths = [DEST + "/" + key for key in SOURCES] + [MONTAGE]
    guard(*paths)
    require(not any(ASSETS.does_asset_exist(path) for path in paths), "Focus assets already installed")
    sequences = retarget_sequences(SOURCES, DEST, source_root=ROOT)
    for sequence in sequences.values():
        save(sequence)
    enter, hold = sequences[INTRO], sequences[HOLD]
    factory = ue.AnimMontageFactory()
    factory.set_editor_property("source_animation", enter)
    factory.set_editor_property("target_skeleton", prop(enter, "skeleton"))
    folder, name = MONTAGE.rsplit("/", 1)
    montage = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.AnimMontage, factory)
    tracks = list(prop(montage, "slot_anim_tracks"))
    tracks[0].set_editor_property("slot_name", slot_name())
    track = prop(tracks[0], "anim_track")
    lead = prop(track, "anim_segments")[0]
    loop = lead.copy()
    start = PREPARATION_SECONDS
    lead.set_editor_property("anim_play_rate", enter.get_play_length() / start)
    require(loop.import_text(f"(StartPos={start})"), "Cannot place aim hold")
    loop.set_editor_property("anim_reference", hold)
    loop.set_editor_property("anim_end_time", hold.get_play_length())
    repeats = max(1, math.ceil((PRESENTATION_SECONDS - start) / hold.get_play_length()))
    loop.set_editor_property("looping_count", repeats)
    track.set_editor_property("anim_segments", [lead, loop])
    tracks[0].set_editor_property("anim_track", track)
    montage.set_editor_property("slot_anim_tracks", tracks)
    rate = prop(montage, "data_model_interface").get_frame_rate()
    seconds = start + repeats * hold.get_play_length()
    prop(montage, "controller").set_number_of_frames(ue.FrameNumber(value=round(seconds*rate.numerator/rate.denominator)))
    result = verify()
    save(montage)
    return result


if __name__ == "__main__":
    stage = os.environ.get("RPG_BOW_ART_STAGE", "verify")
    require(stage in ("author", "verify"), "Unknown focus pose stage")
    report = author() if stage == "author" else verify()
    if os.environ.get("RPG_BOW_ART_PROOF"):
        Path(os.environ["RPG_BOW_ART_PROOF"]).write_text(json.dumps(report, indent=2), encoding="utf-8")
