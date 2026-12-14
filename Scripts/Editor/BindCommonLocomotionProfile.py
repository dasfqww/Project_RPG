"""Bind only the Jog state's BlendSpace input to the native resolved profile.

Read-only verification by default. Use RPG_PACK_BIND=1 and an explicit
RPG_PACK_PRIVATE_ROOT to edit a physical copy of ABP_Player. The original
tracked BlendSpace remains the CDO fallback, and the local profile is optional.
"""

import json
import os
from pathlib import Path

import unreal as ue


ROOT = "/Game/Blueprints/Character/Player/Anim/"
ABP = ROOT + "ABP_Player"
BASELINE = ROOT + "BlendSpace/BS_Unarmed"
VARIABLE = "UnarmedLocomotionBlendSpace"


def require(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def inspect(bp):
    graphs = {}
    jog = None
    for graph in ue.BlueprintEditorLibrary.list_graphs(bp):
        editor = ue.BlueprintGraphEditor.get_graph_editor(graph)
        nodes = editor.list_all_nodes()
        path = graph.get_path_name().removeprefix(bp.get_path_name())
        graphs[path] = {}
        for n in nodes:
            graphs[path][n.get_name()] = {
                "class": n.get_class().get_name(),
                "pins": {str(p.get_pin_name()): {
                    "value": str(p.get_pin_value()),
                    "links": sorted(q.get_owning_node().get_name()+":"+str(q.get_pin_name())
                                    for q in p.list_connected_pins())}
                    for p in n.list_all_pins()}}
            if path.endswith(".UnarmedLocomotion.AnimStateNode_1.Jog") and n.get_class().get_name() == "AnimGraphNode_BlendSpacePlayer":
                require(jog is None, "Ambiguous Jog player")
                jog = (path, editor, n)
    require(jog is not None, "Expected the existing unarmed Jog state")
    return graphs, jog


def pin(node, name):
    matches = [p for p in node.list_all_pins() if str(p.get_pin_name()) == name]
    require(len(matches) == 1, "Missing/ambiguous pin: " + name)
    return matches[0]


def guard():
    root_text = os.environ.get("RPG_PACK_PRIVATE_ROOT", "")
    require(root_text, "Binding requires a private project")
    root = Path(root_text).absolute()
    require(root == Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute(), "Wrong private project")
    file = root / "Content/Blueprints/Character/Player/Anim/ABP_Player.uasset"
    require(file.is_file() and file.resolve() == file.absolute(), "Refusing to edit through a junction")


def compile_bp(bp):
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    require(bp.get_editor_property("status") == ue.BlueprintStatus.BS_UP_TO_DATE,
            "ABP_Player did not compile cleanly")


def strip_binding(graphs, path, node, getter=None):
    result = json.loads(json.dumps(graphs))
    graph = result[path]
    if getter:
        del graph[getter]
    graph[node]["pins"].pop("BlendSpace", None)
    return result


def main():
    apply = os.environ.get("RPG_PACK_BIND") == "1"
    bp = ue.load_asset(ABP)
    fallback = ue.load_asset(BASELINE)
    require(bp and fallback, "Player animation or baseline missing")
    before, (path, editor, node) = inspect(bp)
    name = node.get_name()
    original = before[path][name]["pins"]
    require(len(original["X"]["links"]) == 1 and len(original["Pose"]["links"]) == 1,
            "Unfamiliar Jog graph")
    if apply and "BlendSpace" not in original:
        guard()
        # Unreal's normal SetPinVisibility API reconstructs the node; changing
        # the optional-pin array directly does not create the graph pin.
        require(ue.Project_RPGEditorUtilities.expose_animation_node_input(node, "BlendSpace"),
                "BlendSpace pin could not be exposed")
        _, (path, editor, node) = inspect(bp)
        asset_pin = pin(node, "BlendSpace")
        getter = editor.add_get_member_variable_node(VARIABLE)
        require(getter is not None, "Native blendspace property unavailable")
        require(pin(getter, VARIABLE).try_create_connection(asset_pin), "Could not connect resolved profile")
        compile_bp(bp)
        cdo = ue.get_default_object(bp.generated_class())
        cdo.set_editor_property("DefaultUnarmedLocomotion", fallback)
        require(ue.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False), "Saving ABP failed")
    compile_bp(bp)
    after, (path, editor, node) = inspect(bp)
    graph = after[path]
    getters = [n for n, d in graph.items() if VARIABLE in d["pins"]]
    require(len(getters) == 1 and graph[getters[0]]["class"] == "K2Node_VariableGet", "Expected a single native getter")
    require(graph[name]["pins"]["BlendSpace"]["links"] == [getters[0]+":"+VARIABLE], "Wrong Jog profile binding")
    if apply and "BlendSpace" not in original:
        require(strip_binding(before, path, name) == strip_binding(after, path, name, getters[0]),
                "Unrelated animation graph changed")
    cdo = ue.get_default_object(bp.generated_class())
    require(cdo.get_editor_property("DefaultUnarmedLocomotion") == fallback, "Missing clean-checkout fallback")
    require(cdo.get_editor_property("UnarmedLocomotionBlendSpace") is None, "Runtime selection must be transient")
    registry = ue.AssetRegistryHelpers.get_asset_registry()
    options = ue.AssetRegistryDependencyOptions()
    options.set_editor_property("include_hard_package_references", True)
    options.set_editor_property("include_soft_package_references", True)
    dependencies = [str(p) for p in registry.get_dependencies(ABP, options)]
    require(not any(p.startswith("/Game/LocalRPGAnimations") or p.startswith("/Game/Characters/Animations/Packs/RPG_Animations_Pack")
                    for p in dependencies), "Shared ABP must not require the licensed local pack")
    result = {"saved": apply, "compiled": True, "fallback": fallback.get_path_name(),
              "jog_graph": path, "getter": getters[0], "local_pack_dependency": False}
    proof = os.environ.get("RPG_PACK_PROOF")
    if proof:
        Path(proof).write_text(json.dumps(result, indent=2), encoding="utf-8")
    ue.log("RPG_COMMON_LOCOMOTION_BIND_COMPLETE")


if __name__ == "__main__":
    main()
