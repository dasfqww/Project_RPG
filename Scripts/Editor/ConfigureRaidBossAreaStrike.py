"""Author or verify the five raid melee abilities in the Unreal editor.

Run with -RPGApplyRaidBossAreaStrike to update the saved defaults. Without that
switch the commandlet checks the saved assets, including the split finisher.
"""
import math

import unreal


ROOT = "/Game/Blueprints/Character/NPC/"
# Contact in the source sequence, measured on SwordMan's weapon +Z at mesh scale 1.25.
SWING = 2.225
UPPERCUT = 3.067
CROSS_CUT = 1.806
SLAM = 4.050
CONTACT = {"Strike": CROSS_CUT, "HeavyStrike": UPPERCUT,
           "Slash1": SWING, "Slash2": UPPERCUT, "Slash3": CROSS_CUT}


def montage_time(montage, source_time):
    """Convert a blade pose to montage seconds, including the accelerated combo tail."""
    tracks = montage.get_editor_property("slot_anim_tracks")
    if len(tracks) != 1 or montage.get_editor_property("rate_scale") != 1.0:
        raise RuntimeError("Unexpected SwordMan montage layout")
    segments = tracks[0].get_editor_property("anim_track").get_editor_property("anim_segments")
    sequence = montage.get_first_anim_reference()
    for segment in segments:
        get = segment.get_editor_property
        if (get("anim_reference") != sequence or get("looping_count") != 1 or
                sequence.get_editor_property("rate_scale") != 1.0 or get("anim_play_rate") <= 0):
            raise RuntimeError("Unexpected SwordMan segment timing")
        if get("anim_start_time") <= source_time < get("anim_end_time"):
            return get("start_pos") + (source_time - get("anim_start_time")) / get("anim_play_rate")
    raise RuntimeError("Contact pose is outside the montage")


def footprint(cdo, *, reach, angle=None, half_width=None):
    # Use the native struct via the property. The enum and struct have similar Python names.
    shape = cdo.get_editor_property("hit_shape").copy()
    # Reset inactive fields too. The second shape must not inherit the first swing on reload.
    common = "LocalRotation=(Pitch=0,Yaw=0,Roll=0),HalfHeight=120,InnerRadius=0,Length=500"
    if angle:
        data = (f"Type=Sector,Radius={reach},AngleDegrees={angle},LocalOffset=(X=0,Y=0,Z=0),"
                "BoxHalfExtent=(X=100,Y=100,Z=100)")
    else:
        data = (f"Type=Box,Radius=300,AngleDegrees=90,LocalOffset=(X={reach/2},Y=0,Z=0),"
                f"BoxHalfExtent=(X={reach/2},Y={half_width},Z=120)")
    if not shape.import_text(f"({data},{common})"):
        raise RuntimeError("Invalid SwordMan hit shape")
    return shape


def attack_values(cdo, name):
    montage = cdo.get_editor_property("presentation_montage")
    expected = "AM_" + ("Greatsword" if name.startswith("Slash") else "RaidSwordMan_") + name
    if not montage or montage.get_name() != expected:
        raise RuntimeError("Refusing to retime a different animation on " + name)
    windup = cdo.get_editor_property("windup_seconds")
    contact = montage_time(montage, CONTACT[name])
    rate = contact / windup
    uppercut = name in ("HeavyStrike", "Slash2")
    # Root lock removes the source sequence's forward drift. In the actual arena the tip
    # reaches 226-235 cm (cuts), 253 cm (uppercut), and 204 cm (slam). Include a fixed
    # allowance for the player center in the displayed shape, never expand it at hit time.
    reach = 285 if uppercut else 260
    shape = (footprint(cdo, reach=reach, half_width=90) if uppercut else
             footprint(cdo, reach=reach, angle={"Strike": 130, "Slash1": 150, "Slash3": 170}[name]))
    values = dict(target_ground_at_player=False, hit_all_threat_participants=True, use_custom_hit_shape=True,
                  hit_shape=shape, presentation_play_rate=rate, MaximumActivationDistance=float(reach),
                  second_impact_delay_seconds=0.0)
    if name.startswith("Slash"):
        values["recovery_seconds"] = max(.35, math.ceil(1000 * (montage.get_play_length() / rate - windup)) / 1000.)
    if name == "Slash3":
        if cdo.get_editor_property("security_profile").get_editor_property("maximum_hits_per_activation") < 2:
            raise RuntimeError("Finisher needs two authorized damage windows")
        values["second_hit_shape"] = footprint(cdo, reach=240, half_width=80)
        values["second_impact_delay_seconds"] = (montage_time(montage, SLAM) - contact) / rate
    return values


def differs(actual, expected):
    if isinstance(expected, float):
        return not math.isclose(actual, expected, abs_tol=.0001)
    if hasattr(expected, "export_text"):
        return actual.export_text() != expected.export_text()
    return actual != expected


def main():
    apply = "-rpgapplyraidbossareastrike" in unreal.SystemLibrary.get_command_line().lower()
    for name in CONTACT:
        prefix = ("Raid/SwordManCombo/GameplayAbility/GA_Greatsword" if name.startswith("Slash")
                  else "SwordMan/GameplayAbility/GA_RaidSwordMan_")
        bp = unreal.load_asset(ROOT + prefix + name)
        cdo = unreal.get_default_object(bp.generated_class())
        if not isinstance(cdo, unreal.RPGBossTelegraphedStrikeAbility):
            raise RuntimeError("Unexpected SwordMan attack class")
        values = attack_values(cdo, name)
        if apply and any(differs(cdo.get_editor_property(k), v) for k, v in values.items()):
            bp.modify()
            for key, value in values.items():
                cdo.set_editor_property(key, value)
            unreal.BlueprintEditorLibrary.compile_blueprint(bp)
            if ("ERROR" in str(bp.get_editor_property("status")).upper() or
                    not unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False)):
                raise RuntimeError("Could not save " + name)
            cdo = unreal.get_default_object(bp.generated_class())
        for key, value in values.items():
            if differs(cdo.get_editor_property(key), value):
                raise RuntimeError(f"Incorrect SwordMan setting {name}.{key}")
        unreal.log(f"RAID_MELEE {name} Rate={values['presentation_play_rate']:.6f} "
                   f"Delay={values.get('second_impact_delay_seconds', 0):.6f} "
                   + cdo.get_editor_property("hit_shape").export_text())
    unreal.log(f"RAID_MELEE COMPLETE Applied={int(apply)}")


if __name__ == "__main__":
    main()
