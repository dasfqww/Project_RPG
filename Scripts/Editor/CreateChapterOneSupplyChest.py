"""Build the Chapter One supply alcove and its one-row world-loot table."""
import hashlib
import json
import os
from pathlib import Path

import unreal


MAP = "/Game/Maps/Progression/L_ProgressionIntro1"
TABLE = "/Game/Maps/Progression/DT_ChapterOneSupplyChest"
TABLE_TEMPLATE = "/Game/Blueprints/GameData/Item/DT_ItemDrop"
ROW = "SupplyChest"
TAG = "ChapterOne.SupplyAlcove"
POTION_TAG = "GameItem.Consume.Potion.Red.Large"
PICKUPS = ["/Game/Maps/Progression/BP_SupplyChestPotion", "/Game/Blueprints/Item/Consume/BP_PickUp_Red",
           "/Game/Blueprints/Item/BP_PickUp_Red"]
CHEST_LOCATION = (1730, -1700, 0)
CHEST_SCALE = 1.20
CHEST_ASSETS = "/Game/Environment/Props/MineSupplyChest/GameAssets"
CHEST_BODY = CHEST_ASSETS + "/SM_MineSupplyChest_Body"
CHEST_LID = CHEST_ASSETS + "/SM_MineSupplyChest_Lid"
LID_HINGE = (0, -26, 44.9)
WALLS = {
    "SupplyAlcove_West": ((1390, -1700, 125), (0.42, 4.30, 2.50)),
    "SupplyAlcove_Back": ((1725, -1915, 125), (7.00, 0.42, 2.50)),
    "SupplyAlcove_East": ((2070, -1700, 125), (0.42, 4.30, 2.50)),
}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(package, extension):
    path = Path(unreal.Paths.project_content_dir()) / (package[6:] + extension)
    return hashlib.sha256(path.read_bytes()).hexdigest()


def spawn(actors, actor_class, label, location):
    actor = actors.spawn_actor_from_class(actor_class, unreal.Vector(*location))
    require(actor is not None, "Could not place " + label)
    actor.set_actor_label(label)
    actor.tags = [TAG]
    return actor


def near_vector(value, expected):
    return (value - expected).length() < 0.01


def configure_chest_model(chest, lid):
    body_mesh = unreal.load_asset(CHEST_BODY)
    lid_mesh = unreal.load_asset(CHEST_LID)
    require(body_mesh and lid_mesh, "Missing production chest meshes.")
    body = chest.get_editor_property("chest_mesh")
    hinge = chest.get_editor_property("lid_hinge")
    chest.set_actor_location(unreal.Vector(*CHEST_LOCATION), False, True)
    scale = unreal.Vector(CHEST_SCALE, CHEST_SCALE, CHEST_SCALE)
    chest.set_actor_scale3d(scale)
    body.set_static_mesh(body_mesh)
    body.set_editor_property("override_materials", [])
    body.set_collision_profile_name("BlockAllDynamic")
    hinge.set_relative_location(unreal.Vector(*LID_HINGE), False, True)
    hinge.set_relative_rotation(unreal.Rotator(0, 0, 0), False, True)

    component = lid.static_mesh_component
    component.set_mobility(unreal.ComponentMobility.MOVABLE)
    component.set_static_mesh(lid_mesh)
    component.set_editor_property("override_materials", [])
    component.set_collision_profile_name("NoCollision")
    require(lid.attach_to_component(hinge, "", unreal.AttachmentRule.SNAP_TO_TARGET,
            unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False),
            "Could not attach the new lid to the existing hinge.")
    component.set_relative_location(unreal.Vector(0, 0, 0), False, True)
    component.set_relative_rotation(unreal.Rotator(0, 0, 0), False, True)
    lid.set_actor_scale3d(scale)


def verify_chest_model(chest, lid):
    body = chest.get_editor_property("chest_mesh")
    hinge = chest.get_editor_property("lid_hinge")
    require(body.static_mesh == unreal.load_asset(CHEST_BODY), "Unexpected chest body mesh.")
    require(lid.static_mesh_component.static_mesh == unreal.load_asset(CHEST_LID), "Unexpected chest lid mesh.")
    scale = unreal.Vector(CHEST_SCALE, CHEST_SCALE, CHEST_SCALE)
    require(near_vector(chest.get_actor_location(), unreal.Vector(*CHEST_LOCATION))
            and near_vector(chest.get_actor_scale3d(), scale), "Wrong supply chest placement.")
    require(near_vector(hinge.get_editor_property("relative_location"), unreal.Vector(*LID_HINGE)),
            "Wrong hinge offset: " + str(hinge.get_editor_property("relative_location")))
    require(lid.root_component.get_attach_parent() == hinge, "Wrong lid attachment parent.")
    require(near_vector(lid.get_actor_location(), hinge.get_world_location()),
            f"Lid pivot {lid.get_actor_location()} differs from hinge {hinge.get_world_location()}.")
    require(near_vector(lid.get_actor_scale3d(), scale), "Wrong lid scale: " + str(lid.get_actor_scale3d()))
    require(str(body.get_collision_profile_name()) == "BlockAllDynamic"
            and str(lid.static_mesh_component.get_collision_profile_name()) == "NoCollision", "Wrong chest collision.")
    for component in (body, lid.static_mesh_component):
        for index in range(component.get_num_materials()):
            material = component.get_material(index)
            require(material and material.get_path_name().startswith(CHEST_ASSETS + "/Materials/"),
                    "A placeholder material still overrides the chest.")


def existing_potion():
    for path in PICKUPS:
        pickup = unreal.EditorAssetLibrary.load_blueprint_class(path)
        if pickup is None:
            continue
        defaults = unreal.get_default_object(pickup)
        manifest = defaults.get_editor_property("item_manifest")
        tag = manifest.get_editor_property("item_tag").get_editor_property("tag_name")
        category = manifest.get_editor_property("item_category")
        if str(tag) == POTION_TAG and category != unreal.ItemCategory.NONE:
            return pickup
    raise RuntimeError("No existing pickup registered as the large red potion.")


def ensure_table(pickup, apply):
    assets = unreal.EditorAssetLibrary
    data_tables = unreal.DataTableFunctionLibrary
    table = assets.load_asset(TABLE) if assets.does_asset_exist(TABLE) else None
    created = table is None
    if created:
        require(apply, "The supply chest table is missing.")
        table = assets.duplicate_asset(TABLE_TEMPLATE, TABLE)
        require(table is not None, "Could not create the supply chest table.")
        data = [{"Name": ROW, "DropItemList": [{
            "ItemClass": pickup.get_path_name(), "DropQuantity": 1, "DropChance": 1.0,
        }], "RewardItemList": []}]
        require(data_tables.fill_data_table_from_json_string(table, json.dumps(data)), "Loot row import failed.")
    rows = json.loads(data_tables.export_data_table_to_json_string(table))
    require(len(rows) == 1 and rows[0]["Name"] == ROW and not rows[0]["RewardItemList"],
            "Expected one world-drop row without a settlement reward.")
    drops = rows[0]["DropItemList"]
    require(len(drops) == 1 and pickup.get_path_name() in drops[0]["ItemClass"]
            and drops[0]["DropQuantity"] == 1 and drops[0]["DropChance"] == 1.0,
            "Expected one guaranteed large health potion.")
    if created:
        require(assets.save_loaded_asset(table, only_if_is_dirty=False), "Supply chest table save failed.")
    return table, created


def main():
    proof = Path(os.environ["RPG_CACHE_REPORT"])
    require(proof.is_absolute(), "An absolute report path is required.")
    result = {"passed": False, "saved": False, "table_saved": False}
    try:
        subsystem = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
        require(subsystem.get_game_world() is None, "Preserving active play session.")
        dirty = unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()
        require(not any(package.get_name() == MAP for package in dirty), "Preserving unsaved Intro1 map.")
        apply = "-rpgcreatechapteronesupplychest" in unreal.SystemLibrary.get_command_line().lower().split()
        before = digest(MAP, ".umap")
        pickup = existing_potion()
        table, result["table_saved"] = ensure_table(pickup, apply)
        world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
        require(world is not None, "The existing Intro1 map is required.")
        mode = world.get_world_settings().get_editor_property("default_game_mode")
        require(mode is not None and mode.get_name() == "BP_Intro1GameMode_C", "Unexpected Intro1 mode.")
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        existing = list(actors.get_all_level_actors())
        require({"S01_Glove", "S01_Nameplate", "S01_Yuna"}.issubset(a.get_actor_label() for a in existing),
                "Expected the published S01 placements.")
        owned = [actor for actor in existing if TAG in [str(tag) for tag in actor.tags]]
        new = not owned and apply
        if new:
            cube = unreal.load_asset("/Engine/BasicShapes/Cube")
            wood = unreal.load_asset("/Game/Environment/Packs/Arena/Materials/MI_WoodAndMetal")
            require(cube and wood, "Supply alcove materials are missing.")
            for label, (location, scale) in WALLS.items():
                block = spawn(actors, unreal.StaticMeshActor, label, location)
                block.set_actor_scale3d(unreal.Vector(*scale))
                mesh = block.static_mesh_component
                mesh.set_static_mesh(cube)
                mesh.set_material(0, wood)
                mesh.set_collision_profile_name("BlockAll")
            chest = spawn(actors, unreal.RPGTreasureChest, "SupplyChest", CHEST_LOCATION)
            lid = spawn(actors, unreal.StaticMeshActor, "SupplyChest_Lid", CHEST_LOCATION)
            configure_chest_model(chest, lid)
            source = chest.get_editor_property("loot_source")
            source.set_editor_property("drop_table", table)
            source.set_editor_property("drop_row", ROW)
            light = spawn(actors, unreal.PointLight, "SupplyAlcove_Light", (1730, -1620, 170))
            component = light.get_editor_property("light_component")
            component.set_editor_property("intensity", 320.0)
            component.set_editor_property("attenuation_radius", 310.0)
            component.set_editor_property("light_color", unreal.Color(255, 186, 112, 255))
            all_actors = list(actors.get_all_level_actors())
            require(set(existing).issubset(all_actors), "An existing Intro1 actor was removed.")
            owned = [actor for actor in all_actors if TAG in [str(tag) for tag in actor.tags]]
        labels = {a.get_actor_label(): a for a in owned}
        expected = set(WALLS) | {"SupplyChest", "SupplyChest_Lid", "SupplyAlcove_Light"}
        legacy = labels.keys() == (expected | {"SupplyChest_Latch"})
        require(len(owned) == len(labels) and (labels.keys() == expected or legacy),
                "Expected one chest, one light and the alcove props.")
        for label, (location, _) in WALLS.items():
            require(labels[label].get_actor_location() == unreal.Vector(*location), "Alcove prop moved: " + label)
        chest = labels["SupplyChest"]
        require(chest.get_class() == unreal.RPGTreasureChest.static_class(), "Wrong supply chest actor.")
        source = chest.get_editor_property("loot_source")
        require(source.get_editor_property("trigger") == unreal.RPGLootSourceTrigger.OPEN
                and source.get_editor_property("maximum_events") == 1
                and source.get_editor_property("drop_table") == table
                and str(source.get_editor_property("drop_row")) == ROW, "Wrong chest loot binding.")
        if legacy:
            require(apply, "Apply the production chest model migration first.")
            cube = unreal.load_asset("/Engine/BasicShapes/Cube")
            require(chest.get_editor_property("chest_mesh").static_mesh == cube
                    and labels["SupplyChest_Lid"].static_mesh_component.static_mesh == cube
                    and labels["SupplyChest_Latch"].static_mesh_component.static_mesh == cube,
                    "Preserving a customized chest model.")
            configure_chest_model(chest, labels["SupplyChest_Lid"])
            require(actors.destroy_actor(labels["SupplyChest_Latch"]), "Could not remove the redundant cube latch.")
        verify_chest_model(chest, labels["SupplyChest_Lid"])
        if new or legacy:
            require(digest(MAP, ".umap") == before, "The source map changed during authoring.")
            require(unreal.EditorLoadingAndSavingUtils.save_map(world, MAP), "Intro1 map save failed.")
            result["saved"] = True
        result.update(passed=True, potion=POTION_TAG, pickup=pickup.get_path_name(),
                      map_sha256=digest(MAP, ".umap"), table_sha256=digest(TABLE, ".uasset"))
    finally:
        proof.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
