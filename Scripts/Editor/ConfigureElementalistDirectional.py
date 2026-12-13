"""Build the local staff target-lock profile from the pack's upright Spear D family."""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureCommonLocomotionPack import (
    add_footsteps, audit, foot_contacts, gait_speed, require, retarget_sequences, save,
)
from ConfigureBowDirectionalLocomotion import (
    angular_error, create_directional_profile, measure_angle, verify_directional_clips, verify_directional_profile,
)
from ConfigureElementalistMotions import DEST, ROOT, IDLE, WALK, RUN, SPRINT, guard, verify_profile
from ConfigureSpearShieldDirectional import ANGLES

MOTION = ROOT + "Spear/Movement/"
FOLDER = DEST + "/Directional"
PROFILE = FOLDER + "/BS_ElementalistDirectionalPack"


def layout():
    sources, grid, measured = {}, [], {}
    for angle, suffix in ANGLES.items():
        grid.append((0, angle, DEST + "/" + IDLE, 1.))
        for speed, forward, gait in ((160, WALK, "Walk"), (400, RUN, "Jogging"), (560, SPRINT, "Run")):
            folder = f"{gait}/Base/D/"
            base = f"AS_Sphere_{gait}_D_"
            variant = suffix + "_A" if gait == "Run" and abs(angle) == 90 else suffix
            key = folder + base + variant
            if key not in measured:
                direction = measure_angle(MOTION + key) - measure_angle(MOTION + folder + base + "F")
                measured[key] = dict(direction=direction, speed=gait_speed(key, MOTION))
            require(angular_error(measured[key]["direction"], angle) < 30., "Unexpected root trajectory " + key)
            if angle:
                name = f"A_Elementalist{gait}_{suffix}"
                sources[name] = folder + "InPlace/" + base + variant + "_InPlace"
                path = FOLDER + "/" + name
            else:
                path = DEST + "/" + forward
            grid.append((speed, angle, path, speed / measured[key]["speed"]))
    # Preserve speed-major sample order for the shared directional triangulation.
    return sources, sorted(grid), measured


def main():
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in ("clips", "profile", "author", "verify"), "Unknown stage")
    audit()
    verify_profile()
    sources, grid, measured = layout()
    if stage in ("clips", "author"):
        guard([FOLDER + "/" + name for name in sources] + [PROFILE])
        for clip in retarget_sequences(sources, FOLDER, MOTION).values():
            add_footsteps(clip, foot_contacts(clip))
            save(clip)
    clips = verify_directional_clips(sources, FOLDER, MOTION)
    if stage in ("profile", "author"):
        guard([PROFILE])
        create_directional_profile(PROFILE, grid)
    result = dict(clips=clips, measured=measured)
    if stage != "clips":
        result = verify_directional_profile(PROFILE, grid, clips, measured)
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_ELEMENTALIST_DIRECTIONAL_COMPLETE " + stage)


if __name__ == "__main__":
    main()
