"""Create the independent Bow family using the common ALI_Player contract.

The first stage is normal forward locomotion only; a future directional/aim
profile belongs to this family, not the shared ABP or the GreatSword layers.
By default only reload and verify. RPG_PACK_BIND=1 authorizes new packages in
the physically isolated RPG_PACK_PRIVATE_ROOT; existing assets are never edited.
"""
import json
import copy
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from SeparateGreatSwordAnimLayer import (ROOT, COMMON, SPECIAL, CHILD, NATIVE, NORMAL, DIRECTIONAL,
    layer_editor, compile_bp, graph, defaults, require, asset)
from ConfigureBowLocomotionPack import FALLBACK, PROFILE

BOW_ROOT = ROOT + "AnimLayer/MasterAnimLayer_Bow"
BOW_CHILD = ROOT + "AnimLayer/AnimLayer_Bow"
PROFILE_PATH = PROFILE + ".BS_BowNormalPack"
PROPERTY = "OptionalArmedNormalLocomotionPath"
PLAYER = "AnimGraphNode_BlendSpacePlayer_2"
GETTER = "K2Node_VariableGet_0"
SPEED = "K2Node_PropertyAccess_2"
RESULT = "AnimGraphNode_Root_0"
KEEP = {PLAYER, GETTER, SPEED, RESULT}
REMOVE = {"AnimGraphNode_BlendListByBool_1", "K2Node_CallFunction_1", "AnimGraphNode_BlendSpacePlayer_1",
          "K2Node_VariableGet_1", "K2Node_PropertyAccess_1", "K2Node_PropertyAccess_0"}


def guard():
    private = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(private, "Binding requires a private project")
    root = Path(private).absolute()
    require(root == Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute(), "Wrong private project")
    out = root / "Content/Blueprints/Character/Player/Anim/AnimLayer"
    require(out.resolve() == out.absolute(), "Refusing linked Bow layer output")
    require(not any(ue.EditorAssetLibrary.does_asset_exist(p) for p in (BOW_ROOT, BOW_CHILD)), "Preserve existing Bow layer assets")


def public_dependencies(path):
    options = ue.AssetRegistryDependencyOptions()
    options.set_editor_property("include_hard_package_references", True)
    options.set_editor_property("include_soft_package_references", True)
    dependencies = ue.AssetRegistryHelpers.get_asset_registry().get_dependencies(path, options)
    require(dependencies is not None, "Could not read dependencies: " + path)
    return sorted(str(p) for p in dependencies)


def strip_weapon_jump(nodes):
    """Recognize only the authored Bow jump evaluator and its three native snapshot inputs."""
    output = nodes[RESULT]["pins"]["Result"]["links"]
    require(len(output) == 1, "Unexpected Bow result")
    blend = output[0].split(":")[0]
    pins = nodes[blend]["pins"]
    if nodes[blend]["class"] != "AnimGraphNode_BlendListByBool":
        return nodes, False
    true_pose = pins["BlendPose_0"]["links"][0].split(":")[0]
    if nodes[true_pose]["class"] != "AnimGraphNode_SequenceEvaluator":
        return nodes, False
    previous = pins["BlendPose_1"]["links"][0].split(":")[0]
    require(nodes[previous]["class"] == "AnimGraphNode_BlendListByBool", "Expected existing directional gait")
    removed = {blend, true_pose}
    for var, owner, pin in (("bUseWeaponJumpPose", blend, "bActiveValue"),
                            ("WeaponJumpTime", true_pose, "ExplicitTime"), ("WeaponJumpAnimation", true_pose, "Sequence")):
        link = nodes[owner]["pins"][pin]["links"]
        require(len(link) == 1 and link[0].endswith(":" + var), "Wrong Bow jump binding: " + var)
        getter = link[0].split(":")[0]
        require(nodes[getter]["class"] == "K2Node_VariableGet", "Expected a snapshot getter")
        removed.add(getter)
    require(len(removed) == 5, "Incomplete Bow jump branch")
    result = copy.deepcopy({k: v for k, v in nodes.items() if k not in removed})
    result[RESULT]["pins"]["Result"]["links"] = [previous + ":Pose"]
    result[previous]["pins"]["Pose"]["links"] = [RESULT + ":Result"]
    return result, True


def strip_directional_branch(nodes):
    """Normalize only the explicitly wired optional Bow presentation branches."""
    nodes, _ = strip_weapon_jump(nodes)
    if nodes[RESULT]["pins"]["Result"]["links"] == [PLAYER + ":Pose"]:
        return nodes, False
    link = nodes[RESULT]["pins"]["Result"]["links"]
    require(len(link) == 1 and link[0].endswith(":Pose"), "Invalid Bow directional result")
    blend = link[0].split(":")[0]
    require(nodes[blend]["class"] == "AnimGraphNode_BlendListByBool" and
            nodes[blend]["pins"]["BlendPose_1"]["links"] == [PLAYER + ":Pose"], "Normal pose not retained")
    normal_resolver = nodes[PLAYER]["pins"]["BlendSpace"]["links"][0].split(":")[0]
    base_names = KEEP | {normal_resolver}
    require(len(set(nodes)-base_names) == 5, "Unexpected additional Bow graph nodes")
    result = copy.deepcopy({name: nodes[name] for name in base_names})
    for data in result.values():
        for pin in data["pins"].values():
            pin["links"] = [x for x in pin["links"] if x.split(":")[0] in base_names]
    result[RESULT]["pins"]["Result"]["links"] = [PLAYER + ":Pose"]
    result[PLAYER]["pins"]["Pose"]["links"] = [RESULT + ":Result"]
    return result, True


def create_family():
    guard()
    common = asset(COMMON)
    before = graph(common)
    require(set(before) == KEEP | REMOVE and before[PLAYER]["pins"]["BlendSpace"]["links"] == [GETTER + ":" + NORMAL],
            "Unexpected common graph; inspect before authoring")
    root = ue.EditorAssetLibrary.duplicate_asset(COMMON, BOW_ROOT)
    require(root is not None, "Could not create Bow family root")
    compile_bp(root)
    editor = layer_editor(root)
    nodes = {node.get_name(): node for node in editor.list_all_nodes()}
    require(set(nodes) == KEEP | REMOVE, "Unexpected duplicate graph")
    result, player = nodes[RESULT].find_input_pin("Result"), nodes[PLAYER]
    require(result.break_pin_links(), "Could not disconnect the unconfigured target-lock branch")
    require(player.find_output_pin("Pose").break_pin_links(), "Could not disconnect the ordinary branch")
    require(player.find_output_pin("Pose").try_create_connection(result), "Could not connect the ordinary Bow pose")
    editor.remove_nodes([nodes[name] for name in sorted(REMOVE)])
    require(editor.remove_member_variable(DIRECTIONAL), "Could not remove the unconfigured directional member")
    source = nodes[GETTER].find_output_pin(NORMAL)
    dest = player.find_input_pin("BlendSpace")
    resolver = editor.add_call_function_node("/Script/Project_RPG.RPGPlayerLinkedAnimLayer.GetArmedNormalLocomotion")
    require(resolver is not None and source.break_single_pin_link(dest), "Could not insert native resolver")
    require(source.try_create_connection(resolver.find_input_pin("Fallback")) and
            resolver.find_output_pin("ReturnValue").try_create_connection(dest), "Could not wire native resolver")
    compile_bp(root)
    root_cdo = ue.get_default_object(root.generated_class())
    root_cdo.set_editor_property(NORMAL, asset(FALLBACK))
    root_cdo.set_editor_property(PROPERTY, "")
    factory = ue.AnimBlueprintFactory()
    factory.set_editor_property("parent_class", root.generated_class())
    factory.set_editor_property("target_skeleton", root.get_editor_property("target_skeleton"))
    child = ue.AssetToolsHelpers.get_asset_tools().create_asset("AnimLayer_Bow", ROOT + "AnimLayer", ue.AnimBlueprint, factory)
    require(child is not None, "Could not create data-only Bow layer")
    compile_bp(child)
    child_cdo = ue.get_default_object(child.generated_class())
    child_cdo.set_editor_property(NORMAL, asset(FALLBACK))
    child_cdo.set_editor_property(PROPERTY, PROFILE_PATH)
    for bp in (root, child):
        require(ue.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False), "Could not save " + bp.get_name())
    require(graph(common) == before, "Common graph changed")


def verify():
    common, greatsword, root, child = [asset(p) for p in (COMMON, SPECIAL, BOW_ROOT, BOW_CHILD)]
    interface = asset(ROOT + "ALI_Player")
    # Newly saved packages may not yet have dependency data in this commandlet.
    ue.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([ROOT + "AnimLayer"], True)
    before = {p: graph(bp) for p, bp in ((COMMON, common), (SPECIAL, greatsword))}
    require(root.get_blueprint_parent_class().get_path_name() == NATIVE, "Wrong independent native parent")
    require(child.get_blueprint_parent_class() == root.generated_class(), "Wrong Bow child parent")
    for bp in (root, child):
        compile_bp(bp)
        cdo = ue.get_default_object(bp.generated_class())
        require(ue.SystemLibrary.does_implement_interface(cdo, interface.generated_class()), "Missing ALI_Player")
        require(defaults(bp, (NORMAL,))[NORMAL] == asset(FALLBACK).get_path_name(), "Wrong neutral fallback")
        require(cdo.get_editor_property(PROPERTY) == (PROFILE_PATH if bp == child else ""), "Wrong optional family path")
        deps = public_dependencies(BOW_CHILD if bp == child else BOW_ROOT)
        require(not any(p.startswith(("/Game/LocalRPGAnimations", "/Game/Characters/Animations/Packs/RPG_Animations_Pack")) or
                        "GreatSword" in p or "BS_RageLocomotion" in p or "BS_DefaultLocomotion" in p for p in deps),
                "Bow layer depends on private content or a different weapon family")
    nodes, directional = strip_directional_branch(graph(root))
    require(set(nodes) >= KEEP and len(nodes) == len(KEEP) + 1 and not set(nodes) & REMOVE, "Unexpected Bow graph topology")
    require(nodes[PLAYER]["pins"]["X"]["links"] == [SPEED + ":Value"] and
            nodes[RESULT]["pins"]["Result"]["links"] == [PLAYER + ":Pose"], "Wrong speed/pose wiring")
    link = nodes[PLAYER]["pins"]["BlendSpace"]["links"]
    require(len(link) == 1 and link[0].endswith(":ReturnValue"), "Missing profile resolver")
    resolver = link[0].split(":", 1)[0]
    require(nodes[resolver]["class"] == "K2Node_CallFunction" and
            nodes[resolver]["pins"]["Fallback"]["links"] == [GETTER + ":" + NORMAL], "Wrong fallback wiring")
    call = [n for n in layer_editor(root).list_all_nodes() if n.get_name() == resolver]
    require(len(call) == 1 and "GetArmedNormalLocomotion" in str(call[0].get_node_title()).replace(" ", ""), "Wrong native function")
    require(graph(common) == before[COMMON] and graph(greatsword) == before[SPECIAL], "Another family graph changed")
    weapon = ue.get_default_object(asset("/Game/Blueprints/Weapon/BP_PlayerWeapon").generated_class())
    require(weapon.get_editor_property("player_weapon_data").get_editor_property("weapon_anim_layer_to_link") == asset(CHILD).generated_class(),
            "Existing GreatSword weapon was changed")
    return {"root": BOW_ROOT, "child": BOW_CHILD, "fallback": FALLBACK, "optional_profile": PROFILE_PATH,
            "normal_graph": nodes, "other_family_graphs_unchanged": True, "existing_weapon_unchanged": True,
            "target_lock_directional_profile": directional}


def main():
    if os.environ.get("RPG_PACK_BIND") == "1":
        create_family()
    result = verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_LOCOMOTION_BIND_COMPLETE")


if __name__ == "__main__":
    main()
