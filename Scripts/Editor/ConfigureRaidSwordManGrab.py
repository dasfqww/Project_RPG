"""Install or verify the grab opener on the shipped SwordManCombo preset in Unreal Editor.

Run with -RPGInstallSwordManGrab to author the assets. Default is verification.
"""
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import AssembleRaidSwordManCombo as combo


def opening_task(tree):
    def walk(node):
        for entry in node.get_editor_property("children"):
            task = entry.get_editor_property("child_task")
            if task and str(task.get_editor_property("node_name")) == "OpeningSlash1":
                yield task
            nested = entry.get_editor_property("child_composite")
            if nested:
                yield from walk(nested)
    tasks = list(walk(tree.get_editor_property("root_node")))
    combo.check(len(tasks) == 1, "Expected the phase-one combo opener")
    return tasks[0]


def ramp(time, start, end):
    t = max(0., min(1., (time - start) / (end - start)))
    return t * t * (3. - 2. * t)


def sample(sequence, time):
    return unreal.AnimPoseExtensions.get_anim_pose_at_time(sequence, time, unreal.AnimPoseEvaluationOptions())


def bone(pose, name, world=False):
    space = unreal.AnimPoseSpaces.WORLD if world else unreal.AnimPoseSpaces.LOCAL
    return unreal.AnimPoseExtensions.get_bone_pose(pose, name, space)


def axis_rotation(axis, degrees):
    return axis.rotator_from_axis_and_angle(degrees).quaternion()


def author_impale(folder):
    # Motion is baked onto the boss skeleton so both the server mesh and remote
    # montages carry the weapon. The source stab has its extension at 0.10 s.
    stab = combo.load("/Game/Characters/Animations/Packs/GreatswordComboPack/Animations/InPlace/Dash/Greatsword_DashRightStab_ip")
    idle = sample(combo.load("/Game/Characters/Packs/BossyEnemy/Animations/Boss_Idle"), 0.)
    master = combo.load(combo.ANIMATIONS + "Boss_Attack_Uppercut_RM")
    grip = bone(sample(master, 1.), "weapon")
    path = folder + "/A_RaidSwordImpale"
    seq = unreal.EditorAssetLibrary.duplicate_asset(master.get_path_name().split(".")[0], path)
    combo.check(seq, "Cannot create sword impale sequence")
    seq.set_editor_property("enable_root_motion", False)
    seq.set_editor_property("force_root_lock", True)
    unreal.AnimationLibrary.remove_all_animation_notify_tracks(seq)
    controller = seq.get_editor_property("controller")
    controller.set_number_of_frames(unreal.FrameNumber(75), False)
    tracks = {str(n): [] for n in unreal.AnimationLibrary.get_animation_track_names(seq)}
    source_bones = {str(n) for n in unreal.AnimationLibrary.get_animation_track_names(stab)}
    for frame in range(76):
        time = frame / 30.
        extension = ramp(time, .78, 1.06)
        lift = ramp(time, 1.17, 1.55)
        sweep = ramp(time, 1.73, 2.12)
        blend = ramp(time, 0., .72) * (1. - ramp(time, 2.16, 2.5))
        pose = sample(stab, .10 * extension + .68 * lift)
        arm_lift = axis_rotation(unreal.Vector(1, 0, 0), 39. * lift - 20. * sweep)
        turn = axis_rotation(unreal.Vector(0, 0, 1), 52. * sweep)
        wrist = bone(pose, "hand_r", True).rotation
        sword_axis = (arm_lift * wrist * grip.rotation).get_axis_z()
        direction = unreal.Vector(-.32 * (1. - extension) - .46 * sweep, 1., .48 * lift - .57 * sweep)
        align = sword_axis.find_quat_between_vectors(direction)
        forearm = arm_lift * bone(pose, "lowerarm_r", True).rotation
        shoulder = bone(pose, "clavicle_r", True).rotation
        rotations = {
            "hand_r": forearm.inversed() * align * arm_lift * wrist,
            "upperarm_r": shoulder.inversed() * arm_lift * bone(pose, "upperarm_r", True).rotation,
            "pelvis": turn * bone(pose, "pelvis").rotation,
        }
        for name, keys in tracks.items():
            rest = bone(idle, name)
            source = bone(pose, name) if name in source_bones else rest
            if name == "weapon":
                source = grip
            rotation = rotations.get(name, source.rotation)
            position = rest.translation + (source.translation - rest.translation) * blend
            if name == "pelvis":
                position = rest.translation + (bone(pose, name, True).translation - rest.translation) * blend
            if name == "root":
                position, rotation = unreal.Vector(), unreal.Quat()
            keys.append((position, rest.rotation.slerp_quat(rotation, blend), source.scale3d))
    controller.open_bracket("Bake impale, lift and throw", False)
    try:
        for name, keys in tracks.items():
            positions, rotations, scales = zip(*keys)
            combo.check(controller.set_bone_track_keys(name, positions, rotations, scales, False), "Cannot bake " + name)
    finally:
        controller.close_bracket(False)
    combo.save(seq)
    return seq


def montage_for(sequence, folder, name):
    factory = unreal.AnimMontageFactory()
    factory.set_editor_property("source_animation", sequence)
    factory.set_editor_property("target_skeleton", sequence.get_editor_property("skeleton"))
    montage = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.AnimMontage, factory)
    combo.check(montage, "Could not create " + name)
    combo.save(montage)
    return montage


def verify_blade(sequence):
    def tip(time):
        return bone(sample(sequence, time), "weapon", True).transform_location(unreal.Vector(0, 0, 106.3))
    cocked, contact, lifted, thrown = [tip(t) for t in (.74, 1.15, 1.58, 2.12)]
    combo.check(contact.y > 185. and abs(contact.x) < 25. and contact.y - cocked.y > 60.,
                "Sword misses the forward thrust lane: " + str(contact))
    combo.check(lifted.z - contact.z > 48. and thrown.x < lifted.x - 70.,
                "Sword lift or lateral throw is missing: " + str((lifted, thrown)))



def author_victim(folder):
    source = combo.load("/Game/Blueprints/Character/Player/Manny/Animations/Hero_HitReact_Front")
    seq = unreal.EditorAssetLibrary.duplicate_asset(source.get_path_name().split(".")[0], folder + "/A_RaidImpaledPlayer")
    combo.check(seq, "Cannot create impaled player reaction")
    seq.set_editor_property("enable_root_motion", False)
    seq.set_editor_property("force_root_lock", True)
    unreal.AnimationLibrary.remove_all_animation_notify_tracks(seq)
    controller = seq.get_editor_property("controller")
    rate = seq.get_editor_property("data_model_interface").get_frame_rate()
    frames = round(5. * rate.numerator / rate.denominator)
    controller.set_number_of_frames(unreal.FrameNumber(frames), False)
    tracks = {str(n): [] for n in unreal.AnimationLibrary.get_animation_track_names(seq)}
    controller.open_bracket("Bake impaled hit and suspended pose", False)
    try:
        for frame in range(frames + 1):
            time = frame * 5. / frames
            impact = ramp(time, 0., .18)
            pose = sample(source, .21 * impact)
            pelvis = bone(pose, "pelvis", True).rotation
            curl = axis_rotation(unreal.Vector(-1, 0, 0), 29. * impact)
            for name, keys in tracks.items():
                transform = bone(pose, name)
                if name == "spine_01":
                    transform.rotation = pelvis.inversed() * curl * bone(pose, name, True).rotation
                keys.append(transform)
        for name, keys in tracks.items():
            combo.check(controller.set_bone_track_keys(name, [k.translation for k in keys],
                        [k.rotation for k in keys], [k.scale3d for k in keys], False), "Cannot bake hit " + name)
    finally:
        controller.close_bracket(False)
    combo.save(seq)
    return seq


def main(apply):
    bundle = combo.main()
    boss = combo.default(bundle["boss"])
    styles_owner = boss.get_editor_property("boss_telegraph_presentation")
    startup, definition = bundle["startup"], bundle["definition"]
    phases = list(definition.get_editor_property("phases"))
    entries = list(phases[0].get_editor_property("patterns"))
    task = None if entries else opening_task(bundle["tree"])
    slash = [combo.load(combo.ROOT + "/GameplayAbility/GA_GreatswordSlash" + str(i)).generated_class() for i in (1, 2, 3)]
    folder = combo.ROOT + "/Presentation"
    ga_folder = combo.ROOT + "/GameplayAbility"
    exists = unreal.EditorAssetLibrary.does_asset_exist
    seq_path = folder + "/A_RaidSwordImpale"
    if apply and not exists(seq_path):
        author_impale(folder)
    seq = combo.load(seq_path)
    verify_blade(seq)
    victim_path = folder + "/A_RaidImpaledPlayer"
    if apply and not exists(victim_path):
        author_victim(folder)
    for sequence, name in ((seq, "AM_RaidSwordImpale"), (combo.load(victim_path), "AM_RaidImpaledPlayer")):
        if apply and not exists(folder + "/" + name):
            montage_for(sequence, folder, name)
        segment = combo.load(folder + "/" + name).get_editor_property("slot_anim_tracks")[0].get_editor_property(
            "anim_track").get_editor_property("anim_segments")[0]
        combo.check(segment.get_editor_property("anim_reference") == sequence, "Wrong sequence in " + name)
    montage = combo.load(folder + "/AM_RaidSwordImpale")
    bp_path = ga_folder + "/GA_RaidGrab"
    if apply and not exists(bp_path):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", combo.native("RPGBossGrabAbility"))
        unreal.AssetToolsHelpers.get_asset_tools().create_asset("GA_RaidGrab", ga_folder, unreal.Blueprint, factory)
    bp = combo.load(bp_path)
    asset_class = combo.default(bp)
    if apply and (asset_class.get_editor_property("reach_montage") != montage or
                  abs(asset_class.get_editor_property("reach_time") - 1.15) > .001):
        asset_class.set_editor_property("reach_montage", montage)
        asset_class.set_editor_property("reach_time", 1.15)
        combo.compile_bp(bp)
        combo.save(bp)
    asset_class = combo.default(bp)
    combo.check(asset_class.get_editor_property("reach_montage") == montage and
                abs(asset_class.get_editor_property("reach_time") - 1.15) < .001, "Incorrect impale montage or timing")
    grab = bp.generated_class()
    expected = [grab, slash[0]]
    grants = list(startup.get_editor_property("NPCStartUpAbilities"))
    if apply and grab not in grants:
        startup.set_editor_property("NPCStartUpAbilities", grants + [grab])
        combo.save(startup)
    phase = phases[0]
    if apply and not entries and list(phase.get_editor_property("ability_patterns")) != expected:
        combo.check(list(phase.get_editor_property("ability_patterns")) == slash, "Unexpected opener list")
        phase.set_editor_property("ability_patterns", expected)
        phase.set_editor_property("bRandomizePatterns", False)
        definition.set_editor_property("phases", phases)
        combo.save(definition)
    if apply and task and not task.get_editor_property("bUsePhasePatterns"):
        combo.check(task.get_editor_property("AbilityClass") == slash[0], "Unexpected opening task")
        task.set_editor_property("bUsePhasePatterns", True)
        combo.save(bundle["tree"])
    action = unreal.GameplayTag()
    combo.check(action.import_text('(TagName="Boss.Action.Grab")'), "Grab tag missing")
    styles = list(styles_owner.get_editor_property("styles"))
    def is_grab(style):
        return str(style.get_editor_property("action_tag").get_editor_property("TagName")) == "Boss.Action.Grab"
    if apply and not any(map(is_grab, styles)):
        combo.check(styles_owner.get_outer() == boss, "Style belongs to a different preset")
        style = unreal.RPGBossTelegraphStyle()
        style.set_editor_property("action_tag", action)
        style.set_editor_property("radius", 330.)
        style.set_editor_property("color", unreal.LinearColor(1., .48, .04, 1.))
        style.set_editor_property("material", combo.load(combo.BASE + "/Presentation/M_RaidSwordManTelegraph"))
        styles_owner.modify()
        styles_owner.set_editor_property("styles", styles + [style])
        combo.compile_bp(bundle["boss"])
        combo.save(bundle["boss"])
    styles_owner = combo.default(bundle["boss"]).get_editor_property("boss_telegraph_presentation")
    combo.check(sum(map(is_grab, styles_owner.get_editor_property("styles"))) == 1, "Missing grab warning style")
    combo.check(grab in startup.get_editor_property("NPCStartUpAbilities"), "Grab not granted")
    opener = definition.get_editor_property("phases")[0]
    if entries:
        combo.check(any(p.get_editor_property("ability_class") == grab and not p.get_editor_property("follow_up_strikes")
                        for p in entries), "Missing standalone grab")
    else:
        combo.check(list(opener.get_editor_property("ability_patterns")) == expected and
                    not opener.get_editor_property("bRandomizePatterns"), "Unexpected phase-one pattern order")
        combo.check(task.get_editor_property("bUsePhasePatterns"), "Opening task ignores phase patterns")
    unreal.log("SWORDMAN_GRAB_READY ReachTime=" + str(asset_class.get_editor_property("reach_time")))


if __name__ == "__main__":
    main("-rpginstallswordmangrab" in unreal.SystemLibrary.get_command_line().lower())
