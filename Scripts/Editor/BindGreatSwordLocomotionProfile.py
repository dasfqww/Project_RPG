"""Bind only the GreatSword family's normal gait input to the native optional resolver.

The original Blueprint variable remains the fallback; neither rage, target-lock,
common layer, ABP_Player, weapon class nor slots are edited. Read-only by default.
"""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from SeparateGreatSwordAnimLayer import (ROOT, COMMON, SPECIAL, CHILD, NORMAL, DEFAULTS,
    graph, defaults, layer_editor, compile_bp, collapse_optional_normal, validate, require, asset)

PROFILE = "/Game/LocalRPGAnimations/GreatSword/BS_GreatSwordNormalPack.BS_GreatSwordNormalPack"
PROPERTY = "OptionalArmedNormalLocomotionPath"
PLAYER = "AnimGraphNode_BlendSpacePlayer_2"
GETTER = "K2Node_VariableGet_0"


def guard():
    value = os.environ.get("RPG_PACK_PRIVATE_ROOT")
    require(value, "Binding requires an explicit private project")
    root = Path(value).absolute()
    actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
    require(root == actual, "Wrong private project")
    for path in (SPECIAL, CHILD):
        file = root / "Content" / (path.removeprefix("/Game/") + ".uasset")
        require(file.is_file() and file.resolve() == file.absolute(), "Refusing linked Blueprint output")


def no_local_dependency(path):
    options = ue.AssetRegistryDependencyOptions()
    options.set_editor_property("include_hard_package_references", True)
    options.set_editor_property("include_soft_package_references", True)
    registry = ue.AssetRegistryHelpers.get_asset_registry()
    return not any(str(p).startswith(("/Game/LocalRPGAnimations", "/Game/Characters/Animations/Packs/RPG_Animations_Pack"))
                   for p in registry.get_dependencies(path, options))


def main():
    apply = os.environ.get("RPG_PACK_BIND") == "1"
    root, child, common = asset(SPECIAL), asset(CHILD), asset(COMMON)
    before = graph(root)
    common_before = graph(common)
    normalized = collapse_optional_normal(before, root)
    require(defaults(child) == DEFAULTS, "Original GreatSword defaults changed")
    direct = before[PLAYER]["pins"]["BlendSpace"]["links"] == [GETTER + ":" + NORMAL]
    saved = []
    if apply and direct:
        guard()
        editor = layer_editor(root)
        nodes = {n.get_name(): n for n in editor.list_all_nodes()}
        src = nodes[GETTER].find_output_pin(NORMAL)
        dest = nodes[PLAYER].find_input_pin("BlendSpace")
        resolver = editor.add_call_function_node("/Script/Project_RPG.RPGPlayerLinkedAnimLayer.GetArmedNormalLocomotion")
        require(resolver is not None, "Native linked-layer resolver not built")
        require(src.break_single_pin_link(dest), "Could not detach normal input")
        require(src.try_create_connection(resolver.find_input_pin("Fallback")), "Could not preserve original fallback")
        require(resolver.find_output_pin("ReturnValue").try_create_connection(dest), "Could not wire normal resolver")
        compile_bp(root)
        compile_bp(child)
        cdo = ue.get_default_object(child.generated_class())
        cdo.set_editor_property(PROPERTY, PROFILE)
        for bp in (root, child):
            require(ue.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False), "Could not save " + bp.get_name())
            saved.append(bp.get_path_name())
    # Reload/default validation uses the original separation audit as well.
    audit = validate()
    after = graph(root)
    require(collapse_optional_normal(after, root) == normalized, "Unrelated family graph changed")
    require(graph(common) == common_before, "Common graph changed")
    require(after[PLAYER]["pins"]["BlendSpace"]["links"] != [GETTER+":"+NORMAL], "Missing normal resolver binding")
    require(ue.get_default_object(child.generated_class()).get_editor_property(PROPERTY) == PROFILE,
            "Missing optional family profile path")
    for bp in (root, common):
        require(not ue.get_default_object(bp.generated_class()).get_editor_property(PROPERTY),
                "Unconfigured family inherited a local asset")
    require(defaults(child) == DEFAULTS, "Fallback, rage or directional default changed")
    require(all(no_local_dependency(p) for p in (SPECIAL, CHILD, COMMON, ROOT + "ABP_Player")),
            "A public animation package acquired a hard/soft dependency on local licensed content")
    result = {"saved":saved, "fallback": DEFAULTS[NORMAL], "optional_path":PROFILE,
              "family": audit["cases"], "compiled":audit["compiled"], "common_graph_unchanged":True,
              "family_graph_normalized_unchanged":True, "local_pack_dependency":False,
              "graph":after}
    if os.environ.get("RPG_PACK_PROOF"):
        Path(os.environ["RPG_PACK_PROOF"]).write_text(json.dumps(result,indent=2),encoding="utf-8")
    ue.log("RPG_GREAT_SWORD_LOCOMOTION_BIND_COMPLETE")


if __name__ == "__main__":
    main()