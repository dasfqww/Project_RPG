"""Author optional ground transition clips in a physical isolated project.

RPG_PACK_STAGE=author and RPG_PACK_PRIVATE_ROOT enable writes. The default
stage verifies the generated local sequences without modifying source assets.
"""
import json
import os
import sys
from pathlib import Path
import unreal as ue
sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (ASSETS, BASE, PLAYER_SKELETON, load, prop,
    require, retarget_sequences, save, audit)


DEST = "/Game/LocalRPGAnimations/Common/Transitions"
SOURCES = {
    "A_CommonStart": "Run/Start/A/InPlace/AS_Run_A_Idle_To_F_InPlace",
    "A_CommonStop": "Run/Stop/A/InPlace/AS_Run_A_F_To_Idle_InPlace",
    "A_CommonTurnLeft": "Run/Turn/A/InPlace/AS_Run_A_F_Turn_L90_InPlace",
    "A_CommonTurnRight": "Run/Turn/A/InPlace/AS_Run_A_F_Turn_R90_InPlace",
    "A_CommonTurnAround": "Run/Turn/A/InPlace/AS_Run_A_F_Turn_180_InPlace",
}


def guard():
    root = Path(os.environ["RPG_PACK_PRIVATE_ROOT"]).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong private project")
    out = root / "Content/LocalRPGAnimations/Common/Transitions"
    require(out.resolve() == out.absolute(), "Refusing a linked output")
    require(not any(ASSETS.does_asset_exist(DEST + "/" + n) for n in SOURCES), "Preserve existing transitions")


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
        require(not ue.AnimationLibrary.get_animation_notify_events(clip), "Unexpected transition gameplay notify")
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
    ue.log("RPG_UNARMED_TRANSITIONS_ASSETS_COMPLETE " + stage)


if __name__ == "__main__":
    main()
