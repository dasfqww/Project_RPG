"""Author the public Elementalist layer in a private project or verify a saved pair."""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from BindSpearShieldLocomotion import FOLDER, author, verify

MASTER = FOLDER + "/MasterAnimLayer_Elementalist"
CHILD = FOLDER + "/AnimLayer_Elementalist"
PROFILE = "/Game/LocalRPGAnimations/Elementalist/BS_ElementalistNormalPack.BS_ElementalistNormalPack"


if __name__ == "__main__":
    if os.environ.get("RPG_PACK_STAGE") == "author":
        author(MASTER, CHILD, PROFILE)
    report = verify(MASTER, CHILD, PROFILE, "")
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("RPG_ELEMENTALIST_LAYER_COMPLETE")
