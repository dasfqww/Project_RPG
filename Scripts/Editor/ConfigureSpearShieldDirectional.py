"""Build the knight's optional target-lock locomotion using the common 36-sample grid."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))

from ConfigureBowDirectionalLocomotion import (angular_error, gait_speed, require, measure_angle,
    verify_directional_clips, create_directional_profile, verify_directional_profile,
    retarget_sequences, add_footsteps, foot_contacts, save, ASSETS, audit, os, json, ue)
from ConfigureSpearShieldLocomotion import DEST as NORMAL, MOTION, verify as verify_normal

DEST = NORMAL + "/Directional"
PROFILE = DEST + "/BS_SpearShieldDirectionalPack"
ANGLES = {-180: "B", -135: "B_L45", -90: "F_L90", -45: "F_L45", 0: "F",
          45: "F_R45", 90: "F_R90", 135: "B_R45", 180: "B"}


def layout():
    sources, samples, measured = {}, [], {}
    for speed, gait in ((0, None), (160, "Walk"), (400, "Jogging"), (560, "Jogging")):
        for angle, suffix in ANGLES.items():
            if not gait:
                samples.append((speed, angle, NORMAL + "/A_SpearShieldIdle", 1.))
                continue
            family = "Run" if speed == 560 and not angle else gait
            folder = f"{family}/Base/A/"
            prefix = f"AS_Sphere_{family}_A_"
            original = folder + prefix + suffix
            direction = measure_angle(MOTION + original) - measure_angle(MOTION + folder + prefix + "F")
            require(angular_error(direction, angle) < 30., "Wrong root travel: " + original)
            cadence = gait_speed(original, source_root=MOTION)
            measured[original] = dict(direction=direction, speed=cadence)
            if angle:
                name = f"A_SpearShield{family}_{suffix}"
                sources[name] = folder + "InPlace/" + prefix + suffix + "_InPlace"
                clip = DEST + "/" + name
            else:
                clip = NORMAL + "/A_SpearShield" + {160: "Walk", 400: "Run", 560: "Sprint"}[speed]
            samples.append((speed, angle, clip, speed / cadence))
    return sources, samples, measured


def main():
    stage = os.environ.get("RPG_PACK_STAGE", "verify")
    require(stage in {"author", "clips", "profile", "verify"}, "Unknown stage")
    audit()
    verify_normal()
    sources, samples, measured = layout()
    if stage != "verify":
        value = os.environ.get("RPG_PACK_PRIVATE_ROOT")
        root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
        output = root / "Content/LocalRPGAnimations/SpearShield/Directional"
        require(value and Path(value).absolute() == root and output.resolve() == output, "Private directory required")
    if stage in ("clips", "author"):
        require(not any(ASSETS.does_asset_exist(DEST + "/" + n) for n in sources), "Preserve local motion")
        for clip in retarget_sequences(sources, DEST, source_root=MOTION).values():
            add_footsteps(clip, foot_contacts(clip))
            save(clip)
    clips = verify_directional_clips(sources, DEST, MOTION)
    if stage in ("profile", "author"):
        create_directional_profile(PROFILE, samples)
    result = dict(clips=clips, measured=measured)
    if stage != "clips":
        result = verify_directional_profile(PROFILE, samples, clips, measured)
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_KNIGHT_DIRECTIONAL_COMPLETE " + stage)


if __name__ == "__main__":
    main()