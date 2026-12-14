"""Add the optional target-lock branch to only the existing Bow family.

Read-only default. RPG_PACK_BIND=1 requires physical private copies of the two
Bow BPs. Normal pose remains the false branch; no sword/local hard reference.
"""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from BindBowLocomotionProfile import (BOW_ROOT, BOW_CHILD, ROOT, COMMON, SPECIAL, NORMAL, FALLBACK, PLAYER, GETTER,
    SPEED, RESULT, layer_editor, compile_bp, graph, require, asset, public_dependencies,
    strip_directional_branch, strip_weapon_jump, verify as verify_normal)
from ConfigureBowDirectionalLocomotion import PROFILE

PROPERTY = "OptionalArmedDirectionalLocomotionPath"
PROFILE_PATH = PROFILE + ".BS_BowDirectionalPack"
NATIVE = "/Script/Project_RPG.RPGPlayerLinkedAnimLayer."
FUNCTIONS = ("GetArmedDirectionalLocomotion", "ShouldUseArmedDirectionalLocomotion", "GetArmedLocomotionDirection")


def guard():
    value = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(value, "Explicit private project required")
    root = Path(value).absolute()
    require(root == Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute(), "Wrong private project")
    for path in (BOW_ROOT, BOW_CHILD):
        out = root / "Content" / (path.removeprefix("/Game/") + ".uasset")
        require(out.is_file() and out.resolve() == out.absolute(), "Refusing linked Bow layer output")


def inspect(bp):
    nodes, _ = strip_weapon_jump(graph(bp))
    _, directional = strip_directional_branch(nodes)
    require(directional, "Missing target-lock branch")
    blend = nodes[RESULT]["pins"]["Result"]["links"][0].split(":")[0]
    p = nodes[blend]["pins"]
    def source(pin):
        link = pin["links"]
        require(len(link) == 1, "Expected one directional input")
        return link[0].split(":", 1)[0]
    require(abs(float(p["BlendTime_0"]["value"])-.1) < .0001 and abs(float(p["BlendTime_1"]["value"])-.1) < .0001,
            "Unexpected target-lock blend time")
    player = source(p["BlendPose_0"])
    require(nodes[player]["class"] == "AnimGraphNode_BlendSpacePlayer" and player != PLAYER, "Missing independent directional player")
    q = nodes[player]["pins"]
    require(q["X"]["links"] == [SPEED + ":Value"], "Wrong directional speed input")
    names = [source(q["BlendSpace"]), source(p["bActiveValue"]), source(q["Y"])]
    actual = {n.get_name(): n for n in layer_editor(bp).list_all_nodes()}
    for i, (name, function) in enumerate(zip(names, FUNCTIONS)):
        require(nodes[name]["class"] == "K2Node_CallFunction" and function in str(actual[name].get_node_title()).replace(" ", ""),
                "Wrong directional native function: " + function)
        if i < 2:
            require(nodes[name]["pins"]["Fallback"]["links"] == [GETTER + ":" + NORMAL], "Wrong neutral fallback input")
    return {"blend": blend, "directional_player": player, "native_nodes": names}


def author():
    guard()
    bind_directional(BOW_ROOT, BOW_CHILD, PROFILE_PATH)


def bind_directional(master, family, profile):
    root, child = asset(master), asset(family)
    before = graph(root)
    common_before, sword_before = graph(asset(COMMON)), graph(asset(SPECIAL))
    require(not strip_directional_branch(before)[1], "Already configured; use verification")
    require(ue.Project_RPGEditorUtilities.add_bow_directional_pose_nodes(root), "Could not insert target-lock graph")
    after = graph(root)
    new = set(after) - set(before)
    blends = [name for name in new if after[name]["class"] == "AnimGraphNode_BlendListByBool"]
    players = [name for name in new if after[name]["class"] == "AnimGraphNode_BlendSpacePlayer"]
    require(len(blends) == len(players) == 1, "Incorrect new graph nodes")
    editor = layer_editor(root)
    nodes = {n.get_name(): n for n in editor.list_all_nodes()}
    player, blend = nodes[players[0]], nodes[blends[0]]
    source = nodes[GETTER].find_output_pin(NORMAL)
    require(nodes[SPEED].find_output_pin("Value").try_create_connection(player.find_input_pin("X")), "Cannot bind speed")
    for function, target, pin in ((FUNCTIONS[0], player, "BlendSpace"), (FUNCTIONS[1], blend, "bActiveValue"),
                                  (FUNCTIONS[2], player, "Y")):
        node = editor.add_call_function_node(NATIVE + function)
        require(node is not None, "Missing directional function: " + function)
        if function != FUNCTIONS[2]:
            require(source.try_create_connection(node.find_input_pin("Fallback")), "Cannot bind neutral fallback")
        require(node.find_output_pin("ReturnValue").try_create_connection(target.find_input_pin(pin)), "Cannot bind " + function)
    compile_bp(root)
    compile_bp(child)
    ue.get_default_object(child.generated_class()).set_editor_property(PROPERTY, profile)
    require(strip_directional_branch(graph(root))[0] == before, "Original normal graph changed beyond directional inputs")
    require(graph(asset(COMMON)) == common_before and graph(asset(SPECIAL)) == sword_before, "Other family graph mutated")
    for bp in (root, child):
        require(ue.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False), "Could not save " + bp.get_name())


def verify():
    normal = verify_normal()
    require(normal["target_lock_directional_profile"], "Normal verification did not detect directional graph")
    root, child = asset(BOW_ROOT), asset(BOW_CHILD)
    require(ue.get_default_object(child.generated_class()).get_editor_property(PROPERTY) == PROFILE_PATH and
            not ue.get_default_object(root.generated_class()).get_editor_property(PROPERTY), "Wrong optional directional path settings")
    for path in (BOW_ROOT, BOW_CHILD, ROOT + "ABP_Player", COMMON, SPECIAL):
        require(not any(p.startswith(("/Game/LocalRPGAnimations", "/Game/Characters/Animations/Packs/RPG_Animations_Pack")) for p in public_dependencies(path)),
                "Public BP acquired local animation dependency")
    result = inspect(root)
    result.update({"profile": PROFILE_PATH, "normal_graph_preserved": True, "public_local_dependency": False})
    return result


def main():
    if os.environ.get("RPG_PACK_BIND") == "1":
        author()
    proof = verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(proof, indent=2), encoding="utf-8")
    ue.log("RPG_BOW_DIRECTIONAL_BIND_COMPLETE")


if __name__ == "__main__":
    main()
