"""Author/verify the seven optional unarmed standing-turn clips.

Run author only in an isolated physical project; pack originals and shared ABP
are read-only. InPlace motion is evaluated cosmetically, never as actor rotation.
"""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (ASSETS, BASE, PLAYER_SKELETON,
    load, prop, require, retarget_sequences, save, audit)

DEST = "/Game/LocalRPGAnimations/Common/TurnInPlace"
SOURCES = {
    "A_CommonIdleTurnLeft45": "L45",
    "A_CommonIdleTurnLeft90": "L90",
    "A_CommonIdleTurnLeft135": "L135",
    "A_CommonIdleTurnRight45": "R45",
    "A_CommonIdleTurnRight90": "R90",
    "A_CommonIdleTurnRight135": "R135",
    "A_CommonIdleTurnAround": "180",
}
SOURCES = {name: f"Stand_Idle/Idle_Turn_A/InPlace/AS_Stand_Idle_Turn_A_{angle}_InPlace"
           for name, angle in SOURCES.items()}


def guard():
    root = Path(os.environ["RPG_PACK_PRIVATE_ROOT"]).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong private project")
    out = root / "Content/LocalRPGAnimations/Common/TurnInPlace"
    require(out.resolve() == out.absolute(), "Refusing a linked output")
    require(not any(ASSETS.does_asset_exist(DEST + "/" + n) for n in SOURCES),
            "Preserve existing standing-turn clips")


def verify():
    skeleton = load(PLAYER_SKELETON)
    data = []
    for name, rel in SOURCES.items():
        source = load(BASE + rel)
        clip = load(DEST + "/" + name)
        require(prop(clip, "skeleton") == skeleton and not prop(clip, "enable_root_motion")
                and prop(clip, "force_root_lock"), "Wrong skeleton/root policy: " + name)
        require(clip.get_play_length() > .1 and abs(clip.get_play_length()-source.get_play_length()) < .05,
                "Unexpected turn length: " + name)
        require(not ue.AnimationLibrary.get_animation_notify_events(clip), "Unexpected turn notify: " + name)
        data.append({"name": name, "source": source.get_path_name(), "seconds": clip.get_play_length()})
    return data


def main():
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in {"author", "verify"}, "Unsupported stage")
    audit()
    if stage == "author":
        guard()
        for clip in retarget_sequences(SOURCES, DEST).values():
            save(clip)
    result = verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_UNARMED_TURN_IN_PLACE_ASSETS_COMPLETE " + stage)


if __name__ == "__main__":
    main()