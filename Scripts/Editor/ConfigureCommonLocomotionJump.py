"""Author and verify optional unarmed jump clips in a physical isolated project.

The shared AnimBP consumes the same cosmetic evaluator as ground transitions.
No pack originals, gameplay assets or public dependencies are modified.
"""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (ASSETS, BASE, PLAYER_SKELETON, load, prop,
    require, retarget_sequences, save, audit)


DEST = "/Game/LocalRPGAnimations/Common/Jump"
SOURCES = {
    "A_CommonJumpStart": "Jump/InPlace/AS_Base_Jump_Start_InPlace",
    "A_CommonJumpStartMoving": "Jump/InPlace/AS_Base_Jump_Start_F_InPlace",
    "A_CommonJumpAir": "Jump/AS_Base_Jump_Air_Loop_1",
    "A_CommonLandIdle": "Jump/InPlace/AS_Base_Jump_End_1_InPlace",
    "A_CommonLandWalk": "Jump/InPlace/AS_Base_Jump_End_Walk_InPlace",
    "A_CommonLandRun": "Jump/InPlace/AS_Base_Jump_End_Run_InPlace",
}


def guard():
    root = Path(os.environ["RPG_PACK_PRIVATE_ROOT"]).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong private project")
    out = root / "Content/LocalRPGAnimations/Common/Jump"
    require(out.resolve() == out.absolute(), "Refusing a linked output")
    require(not any(ASSETS.does_asset_exist(DEST + "/" + n) for n in SOURCES), "Preserve existing jump clips")


def verify():
    skeleton = load(PLAYER_SKELETON)
    data = []
    for name, rel in SOURCES.items():
        source = load(BASE + rel)
        clip = load(DEST + "/" + name)
        require(prop(clip, "skeleton") == skeleton and not prop(clip, "enable_root_motion")
                and prop(clip, "force_root_lock"), "Wrong target skeleton or movement policy: " + name)
        require(clip.get_play_length() > .1 and abs(clip.get_play_length()-source.get_play_length()) < .05,
                "Unexpected retargeted length: " + name)
        require(not ue.AnimationLibrary.get_animation_notify_events(clip), "Unexpected jump gameplay notify")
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
    ue.log("RPG_UNARMED_JUMP_ASSETS_COMPLETE " + stage)


if __name__ == "__main__":
    main()
