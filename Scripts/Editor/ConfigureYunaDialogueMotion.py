"""Build the dialogue sequence and bind it to the existing Intro 1 Yuna."""

import unreal


MAP = "/Game/Maps/Progression/L_ProgressionIntro1"
OUTPUT = "/Game/Maps/Progression/A_YunaDialogue"
SOURCE = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Anims/NPC/Dialogue/AS_Dialogue_1"
SOURCE_MESH = "/Game/Characters/Animations/Packs/RPG_Animations_Pack/Model/SKM_Manny"
MANNEQUINS = "/Game/Characters/Packs/StoneGolem/Demo/Characters/Mannequins/"
TARGET_MESH = MANNEQUINS + "Meshes/SKM_Quinn"
IDLE = MANNEQUINS + "Animations/Quinn/MF_Idle"
ASSETS = unreal.EditorAssetLibrary


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def load(path):
    asset = ASSETS.load_asset(path)
    require(asset is not None, "Missing " + path)
    return asset


def build_rig(mesh):
    rig = unreal.new_object(unreal.IKRigDefinition)
    controller = unreal.IKRigController.get_controller(rig)
    require(controller.set_skeletal_mesh(mesh), "Could not initialize " + mesh.get_name())
    require(controller.apply_auto_generated_retarget_definition(), "Could not generate mannequin chains")
    return rig


def build_sequence(target):
    require(not ASSETS.does_asset_exist(OUTPUT), "Preserving the existing dialogue sequence")
    source = load(SOURCE_MESH)
    source_rig = build_rig(source)
    target_rig = build_rig(target)
    retargeter = unreal.new_object(unreal.IKRetargeter)
    controller = unreal.IKRetargeterController.get_controller(retargeter)
    controller.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, source_rig)
    controller.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, target_rig)
    controller.add_default_ops()
    controller.auto_map_chains(unreal.AutoMapChainType.EXACT, True)
    options = unreal.IKRetargetBatchOperationInputs()
    options.set_editor_property("assets_to_retarget", [ASSETS.find_asset_data(SOURCE)])
    options.set_editor_property("source_mesh", source)
    options.set_editor_property("target_mesh", target)
    options.set_editor_property("ik_retarget_asset", retargeter)
    folder, name = OUTPUT.rsplit("/", 1)
    options.set_editor_property("search", SOURCE.rsplit("/", 1)[1])
    options.set_editor_property("replace", name)
    options.set_editor_property("target_path", folder)
    options.set_editor_property("include_referenced_assets", False)
    require(len(unreal.IKRetargetBatchOperation.run_batch_retarget(options)) == 1,
            "Expected a single dialogue animation")
    sequence = load(OUTPUT)
    sequence.set_editor_property("enable_root_motion", False)
    sequence.set_editor_property("force_root_lock", True)
    unreal.AnimationLibrary.remove_all_animation_notify_tracks(sequence)
    require(ASSETS.save_loaded_asset(sequence, only_if_is_dirty=False), "Dialogue sequence save failed")


def bind_map(target, idle, dialogue, apply):
    dirty = unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()
    require(not any(package.get_name() == MAP for package in dirty), "Preserving unsaved Intro 1 map")
    world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    require(world is not None, "Intro 1 could not be loaded")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    matches = [actor for actor in actors.get_all_level_actors()
               if actor.get_actor_label() == "S01_Yuna" and isinstance(actor, unreal.RPGNarrativeNPC)]
    require(len(matches) == 1, "Expected the existing Yuna actor")
    yuna = matches[0]
    mesh = yuna.get_editor_property("dialogue_appearance")
    appearance = yuna.get_editor_property("appearance")
    if apply:
        mesh.set_skeletal_mesh_asset(target)
        mesh.set_relative_location(unreal.Vector(0, 0, -85), False, True)
        mesh.override_animation_data(idle, True, True, 0, 1.0)
        appearance.set_visibility(False)
        yuna.set_editor_property("idle_animation", idle)
        yuna.set_editor_property("dialogue_animation", dialogue)
        require(unreal.EditorLoadingAndSavingUtils.save_map(world, MAP), "Intro 1 map save failed")
    require(mesh.get_skeletal_mesh_asset() == target and not appearance.get_editor_property("visible"),
            "Yuna appearance is missing")
    require(yuna.get_editor_property("idle_animation") == idle
            and yuna.get_editor_property("dialogue_animation") == dialogue, "Yuna animations are missing")


def main():
    flags = unreal.SystemLibrary.get_command_line().lower().split()
    target = load(TARGET_MESH)
    build = "-rpgbuildyunamotion" in flags
    if build:
        build_sequence(target)
    idle, dialogue = load(IDLE), load(OUTPUT)
    skeleton = target.get_editor_property("skeleton")
    require(idle.get_editor_property("skeleton") == skeleton and dialogue.get_editor_property("skeleton") == skeleton,
            "The sequences must match Yuna's skeleton")
    require(not dialogue.get_editor_property("enable_root_motion"), "Yuna must stay in place")
    if not build:
        bind_map(target, idle, dialogue, "-rpgbindyunamotion" in flags)
    unreal.log("YunaDialogueMotion verified: " + dialogue.get_path_name())


main()
