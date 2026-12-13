"""Author the public Elementalist layer in a private project or verify a saved pair."""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from BindSpearShieldLocomotion import FOLDER, author, verify, directional, compile_bp, asset, require
from ConfigureBowActionMotions import insert_jump_branch

MASTER = FOLDER + "/MasterAnimLayer_Elementalist"
CHILD = FOLDER + "/AnimLayer_Elementalist"
PROFILE = "/Game/LocalRPGAnimations/Elementalist/BS_ElementalistNormalPack.BS_ElementalistNormalPack"
DIRECTION = "/Game/LocalRPGAnimations/Elementalist/Directional/BS_ElementalistDirectionalPack.BS_ElementalistDirectionalPack"


def bind_actions():
    root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    private = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(private and root == Path(private).absolute(), "Expected private project")
    for package in (MASTER, CHILD):
        output = root / "Content" / (package[6:] + ".uasset")
        require(output.is_file() and output.resolve() == output, "Refusing linked output")
    directional.bind_directional(MASTER, CHILD, DIRECTION)
    master, child = asset(MASTER), asset(CHILD)
    insert_jump_branch(master)
    for bp in (master, child):
        compile_bp(bp)
        require(ue.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False), "Cannot save layer")


if __name__ == "__main__":
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    if stage == "author":
        author(MASTER, CHILD, PROFILE)
    if stage in ("author", "upgrade"):
        bind_actions()
    report = verify(MASTER, CHILD, PROFILE, DIRECTION)
    require(report["jump"] and report["directional"], "Incomplete Elementalist layer")
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("RPG_ELEMENTALIST_LAYER_COMPLETE")
