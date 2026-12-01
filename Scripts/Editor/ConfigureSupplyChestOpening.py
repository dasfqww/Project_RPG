"""Author or verify the Intro 1 supply chest and potion animations."""

import json
import unreal


MAP = "/Game/Maps/Progression/L_ProgressionIntro1"
SOURCE = "/Game/RPG_Animations_Pack/Anims/Actions/Chest/InPlace/AS_Chest_Open_1_InPlace"
SOURCE_MESH = "/Game/RPG_Animations_Pack/Model/SKM_Manny"
PLAYER_MESH = "/Game/Blueprints/Character/Player/Manny/SKM_PlayerManny"
PLAYER_MONTAGE = "/Game/Blueprints/Character/Player/Anim/Montage/AM_PlayerSkill"
FOLDER = "/Game/Blueprints/Character/Player/Anim/Interaction"
SEQUENCE = FOLDER + "/A_SupplyChestOpen"
MONTAGE = FOLDER + "/AM_SupplyChestOpen"
PICKUP_SOURCE = "/Game/RPG_Animations_Pack/Anims/Actions/Carry/AS_Carry_A_PickUp"
PICKUP_SEQUENCE = FOLDER + "/A_SupplyPotionPickup"
PICKUP_MONTAGE = FOLDER + "/AM_SupplyPotionPickup"
PICKUP_BLUEPRINT = "/Game/Maps/Progression/BP_SupplyChestPotion"
PICKUP_TABLE = "/Game/Maps/Progression/DT_ChapterOneSupplyChest"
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
    require(controller.set_skeletal_mesh(mesh), "Could not initialize rig for " + mesh.get_name())
    require(controller.apply_auto_generated_retarget_definition(), "Could not generate Manny chains")
    return rig


def create_montage(target_mesh, slot, source_path, sequence_path, montage_path):
    require(not ASSETS.does_asset_exist(sequence_path) and not ASSETS.does_asset_exist(montage_path),
            "The output assets already exist. Preserve the authored versions.")
    source_mesh = load(SOURCE_MESH)
    source_rig = build_rig(source_mesh)
    target_rig = build_rig(target_mesh)
    retargeter = unreal.new_object(unreal.IKRetargeter)
    controller = unreal.IKRetargeterController.get_controller(retargeter)
    controller.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, source_rig)
    controller.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, target_rig)
    controller.add_default_ops()
    controller.auto_map_chains(unreal.AutoMapChainType.EXACT, True)

    inputs = unreal.IKRetargetBatchOperationInputs()
    inputs.set_editor_property("assets_to_retarget", [ASSETS.find_asset_data(source_path)])
    inputs.set_editor_property("source_mesh", source_mesh)
    inputs.set_editor_property("target_mesh", target_mesh)
    inputs.set_editor_property("ik_retarget_asset", retargeter)
    inputs.set_editor_property("search", source_path.rsplit("/", 1)[1])
    inputs.set_editor_property("replace", sequence_path.rsplit("/", 1)[1])
    inputs.set_editor_property("target_path", FOLDER)
    inputs.set_editor_property("include_referenced_assets", False)
    results = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
    require(len(results) == 1, "Expected one retargeted animation")
    sequence = load(sequence_path)
    sequence.set_editor_property("enable_root_motion", False)
    sequence.set_editor_property("force_root_lock", True)
    unreal.AnimationLibrary.remove_all_animation_notify_tracks(sequence)

    factory = unreal.AnimMontageFactory()
    factory.set_editor_property("source_animation", sequence)
    factory.set_editor_property("target_skeleton", target_mesh.get_editor_property("skeleton"))
    montage = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        montage_path.rsplit("/", 1)[1], FOLDER, unreal.AnimMontage, factory)
    require(montage is not None, "Could not create the opening montage")
    tracks = list(montage.get_editor_property("slot_anim_tracks"))
    tracks[0].set_editor_property("slot_name", slot)
    montage.set_editor_property("slot_anim_tracks", tracks)
    for asset in (sequence, montage):
        require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), "Could not save " + asset.get_name())


def configure_pickup(target_mesh, slot, apply):
    if apply and not ASSETS.does_asset_exist(PICKUP_MONTAGE):
        create_montage(target_mesh, slot, PICKUP_SOURCE, PICKUP_SEQUENCE, PICKUP_MONTAGE)
    sequence, montage = load(PICKUP_SEQUENCE), load(PICKUP_MONTAGE)
    predecessor = load(MONTAGE)
    skeleton = target_mesh.get_editor_property("skeleton")
    require(sequence.get_editor_property("skeleton") == skeleton
            and montage.get_editor_property("skeleton") == skeleton
            and not sequence.get_editor_property("enable_root_motion"), "Pickup must use the in-place player skeleton")
    require(montage.get_editor_property("slot_anim_tracks")[0].get_editor_property("slot_name") == slot,
            "Pickup slot must use the player AnimBP slot")

    tables = unreal.DataTableFunctionLibrary
    table = load(PICKUP_TABLE)
    rows = json.loads(tables.export_data_table_to_json_string(table))
    require(len(rows) == 1 and rows[0]["Name"] == "SupplyChest" and not rows[0]["RewardItemList"],
            "Unexpected supply chest loot table")
    drops = rows[0]["DropItemList"]
    require(len(drops) == 1 and drops[0]["DropQuantity"] == 1 and drops[0]["DropChance"] == 1.0,
            "The supply chest must award one guaranteed item")
    drop = drops[0]
    if apply and not ASSETS.does_asset_exist(PICKUP_BLUEPRINT):
        package = drop["ItemClass"].split("'")[-2] if "'" in drop["ItemClass"] else drop["ItemClass"]
        parent = unreal.load_class(None, package)
        require(parent is not None and parent.get_name() == "BP_PickUp_Red_C", "Unexpected base potion")
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        folder, name = PICKUP_BLUEPRINT.rsplit("/", 1)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Blueprint, factory)
        require(blueprint is not None, "Could not create the supply potion")
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    blueprint = load(PICKUP_BLUEPRINT)
    potion_class = ASSETS.load_blueprint_class(PICKUP_BLUEPRINT)
    require(potion_class is not None, "Could not load the supply potion class")
    defaults = unreal.get_default_object(potion_class)
    if apply:
        defaults.set_editor_property("collect_montage", montage)
        defaults.set_editor_property("collect_montage_predecessor", predecessor)
        require(ASSETS.save_loaded_asset(blueprint, only_if_is_dirty=False), "Supply potion save failed")
        if potion_class.get_path_name() not in drop["ItemClass"]:
            drop["ItemClass"] = potion_class.get_path_name()
            require(tables.fill_data_table_from_json_string(table, json.dumps(rows)), "Supply table import failed")
            require(ASSETS.save_loaded_asset(table, only_if_is_dirty=False), "Supply table save failed")
    manifest = defaults.get_editor_property("item_manifest")
    tag = manifest.get_editor_property("item_tag").get_editor_property("tag_name")
    require(defaults.get_editor_property("collect_montage") == montage
            and defaults.get_editor_property("collect_montage_predecessor") == predecessor
            and str(tag) == "GameItem.Consume.Potion.Red.Large", "Pickup presentation or inherited potion changed")
    require(potion_class.get_path_name() in tables.export_data_table_to_json_string(table), "Pickup not bound to the table")
    unreal.log("SupplyPotionPickup verified: " + montage.get_path_name())


def configure_map(montage, apply):
    dirty = unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()
    require(not any(package.get_name() == MAP for package in dirty), "The Intro 1 map has unsaved changes.")
    world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    require(world is not None, "The Intro 1 map could not be loaded")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    props = {actor.get_actor_label(): actor for actor in actors.get_all_level_actors()
             if "ChapterOne.SupplyAlcove" in [str(tag) for tag in actor.tags]}
    chest = props["SupplyChest"]
    require(isinstance(chest, unreal.RPGTreasureChest), "Unexpected supply chest actor")
    hinge = chest.get_editor_property("lid_hinge")
    lid = props["SupplyChest_Lid"]
    latch = props["SupplyChest_Latch"]

    if apply:
        hinge.set_relative_location(unreal.Vector(0, -50, 53), False, True)
        for actor in (lid, latch):
            actor.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            actor.attach_to_component(
                hinge, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD,
                unreal.AttachmentRule.KEEP_WORLD, False)
        chest.set_editor_property("opening_montage", montage)

    require(chest.get_editor_property("opening_montage") == montage, "Missing chest montage binding")
    for actor in (lid, latch):
        require(actor.root_component.get_attach_parent() == hinge, "Hinge attachment missing: " + actor.get_actor_label())
    if apply:
        require(unreal.EditorLoadingAndSavingUtils.save_map(world, MAP), "Could not save " + MAP)


def main():
    args = unreal.SystemLibrary.get_command_line().lower().split()
    target_mesh = load(PLAYER_MESH)
    slot = load(PLAYER_MONTAGE).get_editor_property("slot_anim_tracks")[0].get_editor_property("slot_name")
    if "-rpgbuildsupplypickup" in args or "-rpgverifysupplypickup" in args:
        configure_pickup(target_mesh, slot, "-rpgbuildsupplypickup" in args)
        return
    build = "-rpgbuildsupplychestopening" in args
    bind = "-rpgbindsupplychestopening" in args
    if build:
        create_montage(target_mesh, slot, SOURCE, SEQUENCE, MONTAGE)
    sequence, montage = load(SEQUENCE), load(MONTAGE)
    for asset in (sequence, montage):
        require(asset.get_editor_property("skeleton") == target_mesh.get_editor_property("skeleton"),
                "Opening asset is incompatible with the player: " + asset.get_name())
    require(not sequence.get_editor_property("enable_root_motion"), "Opening sequence must be in place")
    track = montage.get_editor_property("slot_anim_tracks")[0]
    require(track.get_editor_property("slot_name") == slot, "Opening slot must use the player AnimBP slot")
    require(1.7 < montage.get_play_length() < 2.0, "Unexpected opening duration")
    if bind or not build:
        configure_map(montage, bind)
    unreal.log("SupplyChestOpening verified: " + montage.get_path_name())


main()
