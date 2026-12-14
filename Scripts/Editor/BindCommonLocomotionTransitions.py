"""Attach the optional transition pose to only the unarmed locomotion branch.

Read-only by default. Set RPG_PACK_BIND=1 and RPG_PACK_PRIVATE_ROOT to edit
an isolated physical ABP_Player package. No existing montage or layer is edited.
"""
import json
import os
import sys
from pathlib import Path
import unreal as ue
sys.path.insert(0, str(Path(__file__).parent))
import BindCommonLocomotionProfile as base


ROOT = ":AnimGraph"
ARMED = "AnimGraphNode_BlendListByBool_0"
LOCOMOTION = "AnimGraphNode_StateMachine_0"
VARIABLES = {
    "bUseUnarmedTransitionPose": "bActiveValue",
    "UnarmedTransitionAnimation": "Sequence",
    "UnarmedTransitionTime": "ExplicitTime",
}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def graph(bp):
    data, _ = base.inspect(bp)
    ed = ue.BlueprintGraphEditor.get_graph_editor_by_name(bp, "AnimGraph")
    return data, ed, {n.get_name(): n for n in ed.list_all_nodes()}


def check_wiring(data):
    nodes = data[ROOT]
    original = nodes[ARMED]["pins"]["BlendPose_1"]["links"]
    require(len(original) == 1 and original[0].endswith(":Pose"), "Missing unarmed output")
    blend = original[0].split(":")[0]
    require(blend != LOCOMOTION and nodes[blend]["class"] == "AnimGraphNode_BlendListByBool", "Missing cosmetic blend")
    bp = nodes[blend]["pins"]
    require(bp["BlendPose_1"]["links"] == [LOCOMOTION + ":Pose"], "Base locomotion pose was replaced")
    eval_links = bp["BlendPose_0"]["links"]
    require(len(eval_links) == 1 and eval_links[0].endswith(":Pose"), "Missing transition branch")
    ev = eval_links[0].split(":")[0]
    require(nodes[ev]["class"] == "AnimGraphNode_SequenceEvaluator", "Expected a non-montage sequence evaluator")
    getters = []
    for var, target in VARIABLES.items():
        owner = blend if target == "bActiveValue" else ev
        links = nodes[owner]["pins"][target]["links"]
        require(len(links) == 1 and links[0].endswith(":" + var), "Wrong snapshot binding: " + var)
        getter = links[0].split(":")[0]
        require(nodes[getter]["class"] == "K2Node_VariableGet", "Expected native variable getter")
        getters.append(getter)
    require(len(set(getters)) == 3, "Missing distinct getters")
    return blend, ev, getters


def main():
    bp = ue.load_asset(base.ABP)
    require(bp is not None, "Player AnimBP not found")
    before, ed, nodes = graph(bp)
    apply = os.environ.get("RPG_PACK_BIND") == "1"
    old_input = before[ROOT][ARMED]["pins"]["BlendPose_1"]["links"]
    changed = False
    if apply and old_input == [LOCOMOTION + ":Pose"]:
        base.guard()
        baseline = ue.load_asset(base.BASELINE)
        idle = next(s.get_editor_property("animation") for s in baseline.get_editor_property("sample_data")
                    if abs(s.get_editor_property("sample_value").x) < .01)
        require(ue.Project_RPGEditorUtilities.add_unarmed_transition_pose_nodes(bp, idle),
                "Failed to insert transition nodes")
        middle, ed, nodes = graph(bp)
        new_names = set(middle[ROOT]) - set(before[ROOT])
        blend = [n for n in new_names if middle[ROOT][n]["class"] == "AnimGraphNode_BlendListByBool"]
        ev = [n for n in new_names if middle[ROOT][n]["class"] == "AnimGraphNode_SequenceEvaluator"]
        require(len(blend) == 1 and len(ev) == 1, "Unexpected created nodes")
        for var, target in VARIABLES.items():
            getter = ed.add_get_member_variable_node(var)
            require(getter is not None, "Missing native snapshot variable " + var)
            target_node = nodes[blend[0] if target == "bActiveValue" else ev[0]]
            require(base.pin(getter, var).try_create_connection(base.pin(target_node, target)), "Cannot bind " + var)
        changed = True
    base.compile_bp(bp)
    after, _, _ = graph(bp)
    blend, ev, getters = check_wiring(after)
    if changed:
        normalized = json.loads(json.dumps(after))
        for n in [blend, ev, *getters]:
            del normalized[ROOT][n]
        normalized[ROOT][ARMED]["pins"]["BlendPose_1"]["links"] = before[ROOT][ARMED]["pins"]["BlendPose_1"]["links"]
        normalized[ROOT][LOCOMOTION]["pins"]["Pose"]["links"] = before[ROOT][LOCOMOTION]["pins"]["Pose"]["links"]
        require(normalized == before, "Unexpected unrelated player graph change")
        require(ue.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False), "ABP save failed")
    registry = ue.AssetRegistryHelpers.get_asset_registry()
    options = ue.AssetRegistryDependencyOptions()
    options.set_editor_property("include_hard_package_references", True)
    options.set_editor_property("include_soft_package_references", True)
    deps = [str(x) for x in registry.get_dependencies(base.ABP, options)]
    require(not any(x.startswith("/Game/LocalRPGAnimations") or x.startswith("/Game/Characters/Animations/Packs/RPG_Animations_Pack") for x in deps),
            "Public ABP must not depend on optional local assets")
    result = {"saved": changed, "compiled": True, "blend": blend, "evaluator": ev, "getters": getters,
              "unarmed_only": True, "local_pack_dependency": False}
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_UNARMED_TRANSITIONS_BIND_COMPLETE")


if __name__ == "__main__":
    main()
