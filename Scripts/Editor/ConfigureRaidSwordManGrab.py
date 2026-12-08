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


def reach_time(seq):
    # The mannequin's mesh-space +Y is forward. Choose the free hand's forward
    # extension in the opening swing and leave time for its follow-through.
    times = [i / 30 for i in range(6, int(min(seq.get_play_length() - .45, 3.0) * 30))]
    options = unreal.AnimPoseEvaluationOptions()
    def forward(pose):
        space = unreal.AnimPoseSpaces.WORLD
        hand = unreal.AnimPoseExtensions.get_bone_pose(pose, "hand_l", space)
        hips = unreal.AnimPoseExtensions.get_bone_pose(pose, "pelvis", space)
        return hand.translation.y - hips.translation.y
    return max(times, key=lambda t: forward(unreal.AnimPoseExtensions.get_anim_pose_at_time(seq, t, options)))


def main(apply):
    bundle = combo.main()
    boss = combo.default(bundle["boss"])
    styles_owner = boss.get_editor_property("boss_telegraph_presentation")
    task = opening_task(bundle["tree"])
    startup, definition = bundle["startup"], bundle["definition"]
    phases = list(definition.get_editor_property("phases"))
    slash = [combo.load(combo.ROOT + "/GameplayAbility/GA_GreatswordSlash" + str(i)).generated_class() for i in (1, 2, 3)]
    folder = combo.ROOT + "/Presentation"
    ga_folder = combo.ROOT + "/GameplayAbility"
    seq_path, montage_path = folder + "/A_RaidGrab", folder + "/AM_RaidGrab"
    bp_path = ga_folder + "/GA_RaidGrab"
    exists = unreal.EditorAssetLibrary.does_asset_exist
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if apply and not exists(seq_path):
        seq = tools.duplicate_asset("A_RaidGrab", folder, combo.load(combo.ANIMATIONS + "Boss_Attack_HandAndSwordSwing_RM"))
        seq.set_editor_property("enable_root_motion", False)
        seq.set_editor_property("force_root_lock", True)
        unreal.AnimationLibrary.remove_all_animation_notify_tracks(seq)
        combo.save(seq)
    seq = combo.load(seq_path)
    if apply and not exists(montage_path):
        factory = unreal.AnimMontageFactory()
        factory.set_editor_property("source_animation", seq)
        factory.set_editor_property("target_skeleton", seq.get_editor_property("skeleton"))
        combo.save(tools.create_asset("AM_RaidGrab", folder, unreal.AnimMontage, factory))
    montage = combo.load(montage_path)
    native = combo.native("RPGBossGrabAbility")
    if apply and not exists(bp_path):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", native)
        bp = tools.create_asset("GA_RaidGrab", ga_folder, unreal.Blueprint, factory)
        combo.default(bp).set_editor_property("reach_montage", montage)
        combo.default(bp).set_editor_property("reach_time", reach_time(seq))
        combo.compile_bp(bp)
        combo.save(bp)
    bp = combo.load(bp_path)
    grab = bp.generated_class()
    expected = [grab, slash[0]]
    asset_class = combo.default(bp)
    combo.check(asset_class.get_editor_property("reach_montage") == montage and
                0 < asset_class.get_editor_property("reach_time") < montage.get_play_length() and
                not seq.get_editor_property("enable_root_motion") and
                not unreal.AnimationLibrary.get_animation_notify_events(seq), "Grab animation settings differ")
    grants = list(startup.get_editor_property("NPCStartUpAbilities"))
    if apply and grab not in grants:
        startup.set_editor_property("NPCStartUpAbilities", grants + [grab])
        combo.save(startup)
    phase = phases[0]
    if apply and list(phase.get_editor_property("ability_patterns")) != expected:
        combo.check(list(phase.get_editor_property("ability_patterns")) == slash, "Unexpected opener list")
        phase.set_editor_property("ability_patterns", expected)
        phase.set_editor_property("bRandomizePatterns", False)
        definition.set_editor_property("phases", phases)
        combo.save(definition)
    if apply and not task.get_editor_property("bUsePhasePatterns"):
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
    combo.check(list(opener.get_editor_property("ability_patterns")) == expected and
                not opener.get_editor_property("bRandomizePatterns"), "Unexpected phase-one pattern order")
    combo.check(task.get_editor_property("bUsePhasePatterns"), "Opening task ignores phase patterns")
    unreal.log("SWORDMAN_GRAB_READY ReachTime=" + str(asset_class.get_editor_property("reach_time")))


if __name__ == "__main__":
    main("-rpginstallswordmangrab" in unreal.SystemLibrary.get_command_line().lower())
