"""Build the independent SpearShield Linked AnimLayer and verify its optional locomotion profile."""
import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from SeparateGreatSwordAnimLayer import (ROOT, COMMON, NATIVE, NORMAL, DIRECTIONAL, asset, compile_bp,
                                        graph, layer_editor, require)
from BindBowLocomotionProfile import (FALLBACK, GETTER, KEEP, PLAYER, PROPERTY, REMOVE, RESULT, SPEED,
                                     public_dependencies, strip_weapon_jump, strip_directional_branch)
import BindBowDirectionalLocomotion as directional

FOLDER = ROOT + "AnimLayer"
MASTER = FOLDER + "/MasterAnimLayer_SpearShield"
CHILD = FOLDER + "/AnimLayer_SpearShield"
PROFILE = "/Game/LocalRPGAnimations/SpearShield/BS_SpearShieldNormalPack.BS_SpearShieldNormalPack"


def author(master_path=MASTER, child_path=CHILD, profile_path=PROFILE):
    root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).resolve()
    private = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(private and root == Path(private).absolute(), "Expected the designated private project")
    output = root / "Content/Blueprints/Character/Player/Anim/AnimLayer"
    require(output.resolve() == output and not any(ue.EditorAssetLibrary.does_asset_exist(p)
            for p in (master_path, child_path)), "Expected unused physical layer packages")
    common = asset(COMMON)
    require(set(graph(common)) == KEEP | REMOVE, "Common armed locomotion topology changed")
    master = ue.EditorAssetLibrary.duplicate_asset(COMMON, master_path)
    require(master, "Could not duplicate the common ALI_Player graph")
    compile_bp(master)
    editor = layer_editor(master)
    nodes = {node.get_name(): node for node in editor.list_all_nodes()}
    result = nodes[RESULT].find_input_pin("Result")
    player = nodes[PLAYER]
    output_pose = player.find_output_pin("Pose")
    require(result.break_pin_links() and output_pose.break_pin_links() and output_pose.try_create_connection(result),
            "Could not select the speed-driven pose")
    editor.remove_nodes([nodes[name] for name in sorted(REMOVE)])
    require(editor.remove_member_variable(DIRECTIONAL), "Unexpected directional state")
    fallback = nodes[GETTER].find_output_pin(NORMAL)
    blend = player.find_input_pin("BlendSpace")
    resolver = editor.add_call_function_node("/Script/Project_RPG.RPGPlayerLinkedAnimLayer.GetArmedNormalLocomotion")
    require(resolver and fallback.break_single_pin_link(blend)
            and fallback.try_create_connection(resolver.find_input_pin("Fallback"))
            and resolver.find_output_pin("ReturnValue").try_create_connection(blend), "Could not connect the native profile resolver")
    compile_bp(master)
    master_defaults = ue.get_default_object(master.generated_class())
    master_defaults.set_editor_property(NORMAL, asset(FALLBACK))
    master_defaults.set_editor_property(PROPERTY, "")
    factory = ue.AnimBlueprintFactory()
    factory.set_editor_property("parent_class", master.generated_class())
    factory.set_editor_property("target_skeleton", master.get_editor_property("target_skeleton"))
    child = ue.AssetToolsHelpers.get_asset_tools().create_asset(child_path.rsplit("/", 1)[1], FOLDER, ue.AnimBlueprint, factory)
    require(child, "Could not create the data-only child")
    compile_bp(child)
    child_defaults = ue.get_default_object(child.generated_class())
    child_defaults.set_editor_property(NORMAL, asset(FALLBACK))
    child_defaults.set_editor_property(PROPERTY, profile_path)
    for bp in (master, child):
        require(ue.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False), "Could not save " + bp.get_name())


DIRECTIONAL_PATH = "/Game/LocalRPGAnimations/SpearShield/Directional/BS_SpearShieldDirectionalPack.BS_SpearShieldDirectionalPack"


def bind_directional():
    root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    private = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(private and root == Path(private).absolute(), "Expected the designated private project")
    for package in (MASTER, CHILD):
        output = root / "Content" / (package[6:] + ".uasset")
        require(output.is_file() and output.resolve() == output, "Refusing linked layer output")
    directional.bind_directional(MASTER, CHILD, DIRECTIONAL_PATH)


def verify(master_path=MASTER, child_path=CHILD, profile_path=PROFILE, directional_path=DIRECTIONAL_PATH):
    master, child, common = asset(master_path), asset(child_path), asset(COMMON)
    interface = asset(ROOT + "ALI_Player").generated_class()
    skeleton = common.get_editor_property("target_skeleton")
    neutral = asset(FALLBACK)
    ue.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([FOLDER], True)
    for bp, parent, profile in ((master, ue.load_class(None, NATIVE), ""), (child, master.generated_class(), profile_path)):
        compile_bp(bp)
        cdo = ue.get_default_object(bp.generated_class())
        require(bp.get_blueprint_parent_class() == parent and bp.get_editor_property("target_skeleton") == skeleton
                and ue.SystemLibrary.does_implement_interface(cdo, interface), "Wrong inheritance, skeleton or ALI")
        require(cdo.get_editor_property(NORMAL) == neutral and cdo.get_editor_property(PROPERTY) == profile,
                "Wrong neutral fallback or optional family profile")
        dependencies = public_dependencies(bp.get_path_name().split(".")[0])
        require(not any(p.startswith(("/Game/LocalRPGAnimations", "/Game/Characters/Animations/Packs/RPG_Animations_Pack"))
                        or "AnimLayer_Bow" in p or "GreatSword" in p for p in dependencies),
                "Public layer references licensed content or another weapon family")
    nodes, jump = strip_weapon_jump(graph(master))
    nodes, has_directional = strip_directional_branch(nodes)
    if has_directional:
        require(directional_path, "Unexpected directional branch")
        directional.inspect(master)
    require(ue.get_default_object(child.generated_class()).get_editor_property(directional.PROPERTY)
            == (directional_path if has_directional else ""), "Unexpected directional profile")
    links = nodes[PLAYER]["pins"]["BlendSpace"]["links"]
    require(len(links) == 1 and links[0].endswith(":ReturnValue"), "Missing profile selection")
    resolver = links[0].split(":", 1)[0]
    require(set(nodes) == KEEP | {resolver} and nodes[resolver]["pins"]["Fallback"]["links"] == [GETTER + ":" + NORMAL]
            and nodes[PLAYER]["pins"]["X"]["links"] == [SPEED + ":Value"]
            and nodes[RESULT]["pins"]["Result"]["links"] == [PLAYER + ":Pose"], "Wrong locomotion graph wiring")
    call = next(n for n in layer_editor(master).list_all_nodes() if n.get_name() == resolver)
    require("GetArmedNormalLocomotion" in str(call.get_node_title()).replace(" ", ""), "Wrong profile resolver")
    return {"directional": has_directional, "jump": jump, "master": master_path, "child": child_path, "optional_profile": profile_path, "fallback": FALLBACK,
            "skeleton": skeleton.get_path_name(), "interface": interface.get_path_name()}


if __name__ == "__main__":
    if os.environ.get("RPG_PACK_BIND") == "1":
        author()
    elif os.environ.get("RPG_PACK_STAGE") == "bind_directional":
        bind_directional()
    report = verify()
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("RPG_SPEAR_SHIELD_LOCOMOTION_LAYER_COMPLETE")
