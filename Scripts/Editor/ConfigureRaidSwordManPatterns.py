"""Author the shared SwordMan pattern preset once with -RPGInstallSwordManPatterns.

The default run checks the saved common tree, controller, grants and phase data.
Keep the legacy combo tree available for reference. Do not rewrite individual GA or montage assets.
"""
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import AssembleRaidSwordManCombo as combo
import CreateRaidBossBTTemplate as template


def pattern(name, ability, weight=1., delay=0., follow=(), approach=False):
    tag = unreal.GameplayTag()
    combo.check(tag.import_text('(TagName="Boss.Pattern.SwordMan.' + name + '")'), "Unknown pattern " + name)
    item = unreal.RPGBossPatternDefinition()
    for key, value in (("pattern_id", tag), ("ability_class", ability), ("weight", weight),
                       ("repeat_delay_seconds", delay), ("follow_up_strikes", list(follow)),
                       ("bCanStartDuringApproach", approach)):
        item.set_editor_property(key, value)
    return item


def configure_tree(tree, apply):
    root = tree.get_editor_property("root_node")
    branch = root.get_editor_property("children")[0]
    combat = branch.get_editor_property("child_composite")
    children = list(combat.get_editor_property("children"))
    target_gate, = [g for g in branch.get_editor_property("decorators")
                    if str(g.get_editor_property("blackboard_key").get_editor_property("selected_key_name")) == "TargetActor"]
    recovery = children[3].get_editor_property("child_task")
    move = children[0].get_editor_property("child_task")
    approach_class = combo.native("BTTask_RPGBossApproach")
    modified = False
    if apply and move.get_class() == unreal.BTTask_MoveTo.static_class():
        combo.check(abs(recovery.get_editor_property("wait_time").get_editor_property("default_value") - .5) < .001,
                    "Unexpected recovery on legacy template")
        move = template.node(tree, approach_class, "ApproachOrPrepare")
        move.set_editor_property("blackboard_key", template.selector("TargetActor", template.native("BlackboardKeyType_Object")))
        children[0] = template.child(move)
        combat.set_editor_property("children", children)
        target_gate.set_editor_property("flow_abort_mode", unreal.BTFlowAbortMode.LOWER_PRIORITY)
        template.scalar(recovery, "wait_time", .6)
        modified = True
    combo.check(move.get_class() == approach_class and
                abs(move.get_editor_property("acceptable_radius").get_editor_property("default_value") - 180.) < .01 and
                not move.get_editor_property("bReachTestIncludesAgentRadius").get_editor_property("default_value") and
                not move.get_editor_property("bReachTestIncludesGoalRadius").get_editor_property("default_value"),
                "Expected center-distance approach")
    combo.check(abs(recovery.get_editor_property("wait_time").get_editor_property("default_value") - .6) < .001 and
                recovery.get_editor_property("random_deviation").get_editor_property("default_value") == 0.,
                "Expected 0.6 s recovery")
    template.verify(tree, template.pair[1])
    return modified


def main(apply):
    bundle = combo.main()
    controller = bundle["controller"]
    definition = bundle["definition"]
    # Work on detached structs before assigning the complete array back to the asset.
    phases = [p.copy() for p in definition.get_editor_property("phases")]
    tree = template.pair[0]
    grants = list(bundle["startup"].get_editor_property("NPCStartUpAbilities"))

    def granted(name):
        result, = [cls for cls in grants if cls.get_name() == name + "_C"]
        return result

    slashes = [granted("GA_GreatswordSlash" + str(index)) for index in (1, 2, 3)]
    for cls, expected_times in zip(slashes, ((1.2, 1.965, 260., 0.), (1.4, 1.522, 285., 0.), (1.6, 3., 260., 1.366162))):
        strike = unreal.get_default_object(cls)
        fields = ("windup_seconds", "recovery_seconds", "MaximumActivationDistance", "second_impact_delay_seconds")
        actual = tuple(strike.get_editor_property(key) for key in fields)
        combo.check(all(abs(a - b) < .001 for a, b in zip(actual, expected_times)) and
                    strike.get_editor_property("bHitAllThreatParticipants") and
                    not strike.get_editor_property("bTargetGroundAtPlayer"),
                    "Check fixed strike " + cls.get_name() + " " + str(actual))
    mechanic = phases[1]
    summon = mechanic.get_editor_property("PhaseEntryAbility")
    guardian_wave = unreal.get_default_object(summon)
    combo.check(abs(mechanic.get_editor_property("health_threshold") - .7) < .001 and
                mechanic.get_editor_property("bInvulnerable") and mechanic.get_editor_property("bSuspendCombatAI") and
                mechanic.get_editor_property("time_limit_seconds") == 30. and
                mechanic.get_editor_property("summon_wave_completion_phase").export_text() ==
                phases[2].get_editor_property("phase_tag").export_text() and
                phases[2].get_editor_property("bRequiresExplicitTransition") and
                mechanic.get_editor_property("required_summon_defeats") in (0, 2) and summon in grants and
                len(guardian_wave.get_editor_property("local_spawn_offsets")) == 2 and
                guardian_wave.get_editor_property("summon_class").get_name() == "BP_Gruntling_Guardian_C",
                "Unexpected Guardian transition " + mechanic.export_text() + " -> " + phases[2].export_text() +
                " summon=" + guardian_wave.get_editor_property("summon_class").get_name() +
                " count=" + str(len(guardian_wave.get_editor_property("local_spawn_offsets"))))
    grab = granted("GA_RaidGrab")
    heavy = granted("GA_RaidSwordMan_HeavyStrike")
    dash = granted("GA_RaidSwordManVariant_Dash")
    hazard = granted("GA_RaidSwordManVariant_GroundHazard")
    dash_defaults = unreal.get_default_object(dash)
    combo.check((dash_defaults.get_editor_property("MinimumActivationDistance"),
                 dash_defaults.get_editor_property("MaximumActivationDistance")) == (400., 800.) and
                dash_defaults.get_editor_property("PatternCooldownSeconds") == 14. and
                str(dash_defaults.get_editor_property("PatternCooldownTag").get_editor_property("TagName"))
                == "Boss.Cooldown.SwordMan.Dash", "Unexpected GAS dash distance or cooldown")
    base = [pattern("FrontalCombo", slashes[0], 3., 8., slashes[1:]),
            pattern("Heavy", heavy, 2.), pattern("Dash", dash, approach=True)]
    expected = {0: base + [pattern("Grab", grab)], 2: base + [pattern("Hazard", hazard, 2.)]}
    weighted = type(phases[0].get_editor_property("pattern_selection")).WEIGHTED
    legacy = all(not phases[i].get_editor_property("patterns") for i in expected)
    if apply and legacy:
        combo.check(list(phases[0].get_editor_property("ability_patterns")) == [grab, slashes[0]],
                    "Install the stock grab and slash preset first")
        combo.check(set(phases[2].get_editor_property("ability_patterns")) == {
            *slashes, heavy, dash, hazard, granted("GA_RaidSwordMan_Strike")}, "Unexpected phase two overrides")
        for index, entries in expected.items():
            phase = phases[index]
            phase.set_editor_property("ability_patterns", [])
            phase.set_editor_property("bRandomizePatterns", False)
            phase.set_editor_property("patterns", entries)
            phase.set_editor_property("pattern_selection", weighted)
        definition.set_editor_property("phases", phases)
    for index, entries in expected.items():
        phase = definition.get_editor_property("phases")[index]
        actual_entries = [item.export_text() for item in phase.get_editor_property("patterns")]
        expected_entries = [item.export_text() for item in entries]
        combo.check(not list(phase.get_editor_property("ability_patterns")) and not phase.get_editor_property("bRandomizePatterns")
                    and phase.get_editor_property("pattern_selection") == weighted and actual_entries == expected_entries,
                    f"Check combat phase {index} {phase.export_text()} expected {expected_entries}")
    tree_changed = configure_tree(tree, apply)
    connected = combo.default(controller).get_editor_property("BTAsset")
    if apply and connected == bundle["tree"]:
        combo.default(controller).set_editor_property("BTAsset", tree)
        combo.compile_bp(controller)
    combo.check(combo.default(controller).get_editor_property("BTAsset") == tree, "Expected the shared tree")
    if tree_changed:
        combo.save(tree)
    if apply and legacy:
        combo.save(definition)
    if connected != tree:
        combo.save(controller)
    unreal.log("SWORDMAN_PATTERNS_READY SharedBT=1 FixedStrikes=3 Weighted=1 IndependentGrab=1")


if __name__ == "__main__":
    main("-rpginstallswordmanpatterns" in unreal.SystemLibrary.get_command_line().lower())
