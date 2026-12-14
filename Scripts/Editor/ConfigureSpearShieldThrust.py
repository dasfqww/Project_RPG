"""Author the knight's optional basic thrust sequence and montage in a private project.

Run with RPG_PACK_STAGE=author and RPG_PACK_PRIVATE_ROOT set to the private copy.
The default verify stage reloads the saved sequence, montage and contact notify.
"""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import ASSETS, PLAYER_SKELETON, load, prop, require, retarget_sequences, save

ROOT = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/Spear/"
SOURCE = "Shield/Attack_B/InPlace/AS_Spear_Shield_Attack_B_1_InPlace"
# Maximum forward right-hand extension relative to the pelvis at frame 11 (30 fps).
HIT_TIME = 11.0 / 30.0
DEST = "/Game/LocalRPGAnimations/SpearShield/Attack"
NAME = "A_SpearShieldBasicThrust"
SEQ = DEST + "/" + NAME
MONTAGE = DEST + "/AM_SpearShieldBasicThrust"
NOTIFY = "SpearShieldThrustHit"


def verify_clip():
    clip, source = load(SEQ), load(ROOT + SOURCE)
    require(prop(clip, "skeleton") == load(PLAYER_SKELETON) and not prop(clip, "enable_root_motion")
            and prop(clip, "force_root_lock"), "Invalid in-place thrust sequence")
    require(abs(clip.get_play_length() - source.get_play_length()) < .01
            and not ue.AnimationLibrary.get_animation_notify_events(clip), "Unexpected thrust timing")
    return clip


def author():
    raw = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(raw, "Set RPG_PACK_PRIVATE_ROOT to the private project")
    root = Path(raw).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    out = root / "Content" / DEST.removeprefix("/Game/")
    require(root == actual and out.resolve() == out.absolute(), "Expected a physical private output folder")
    if not ASSETS.does_asset_exist(SEQ):
        clip = retarget_sequences({NAME: SOURCE}, DEST, source_root=ROOT)[NAME]
        save(clip)
    clip = verify_clip()
    if ASSETS.does_asset_exist(MONTAGE):
        return
    factory = ue.AnimMontageFactory()
    factory.set_editor_property("source_animation", clip)
    factory.set_editor_property("target_skeleton", prop(clip, "skeleton"))
    montage = ue.AssetToolsHelpers.get_asset_tools().create_asset(MONTAGE.rsplit("/", 1)[1], DEST, ue.AnimMontage, factory)
    require(montage is not None, "Could not create thrust montage")
    tracks = list(prop(montage, "slot_anim_tracks"))
    require(len(tracks) == 1, "Expected a single thrust montage track")
    tracks[0].set_editor_property("slot_name", "UpperBodySlot")
    montage.set_editor_property("slot_anim_tracks", tracks)
    ue.AnimationLibrary.add_animation_notify_track(montage, "Contact")
    notify = ue.AnimationLibrary.add_animation_notify_event(montage, "Contact", HIT_TIME, ue.AnimNotify_PlayMontageNotify)
    require(notify, "Could not create the thrust contact notify")
    notify.set_editor_property("notify_name", NOTIFY)
    save(montage)


def verify():
    clip, montage = verify_clip(), load(MONTAGE)
    tracks = prop(montage, "slot_anim_tracks")
    require(prop(montage, "skeleton") == prop(clip, "skeleton") and len(tracks) == 1
            and str(prop(tracks[0], "slot_name")) == "UpperBodySlot"
            and montage.get_first_anim_reference() == clip, "Invalid thrust montage track")
    require(abs(montage.get_play_length() - clip.get_play_length()) < .01, "Invalid thrust montage length")
    events = ue.AnimationLibrary.get_animation_notify_events(montage)
    require(len(events) == 1, "Expected one thrust contact notify")
    notify = prop(events[0], "notify")
    time = ue.AnimationLibrary.get_anim_notify_event_trigger_time(events[0])
    require(isinstance(notify, ue.AnimNotify_PlayMontageNotify) and str(prop(notify, "notify_name")) == NOTIFY
            and abs(time - HIT_TIME) < .01, "Wrong thrust contact cue")
    return {"source": ROOT + SOURCE, "sequence": SEQ, "montage": MONTAGE, "slot": "UpperBodySlot",
            "seconds": montage.get_play_length(), "notify": NOTIFY, "contact_seconds": time}


if __name__ == "__main__":
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in {"author", "verify"}, "Unknown thrust motion stage")
    if stage == "author":
        author()
    result = verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_SPEAR_SHIELD_THRUST_COMPLETE " + stage)
