"""Build the optional Pilgrim Cleric class using installed staff clips.

In a separate project, run UnrealEditor-Cmd -run=pythonscript -script=<this file>
with RPG_PILGRIM_AUTHOR_ROOT=<absolute project folder> to create missing content
in an empty PilgrimCleric directory. Unset it for read-only verification.
"""
import json
import os
from pathlib import Path

import unreal as ue

ASSETS = ue.EditorAssetLibrary
ROOT = "/Game/LocalRPGAnimations/PilgrimCleric/"
CLASS = ROOT + "DA_Class_PilgrimCleric"
PROFILE = ROOT + "DA_PilgrimCleric_Development"
ANIM = "/Game/LocalRPGAnimations/Elementalist/Attack/AM_"
TABLE = "/Game/Blueprints/GameData/Skill/DT_Skill"
NATIVE = "/Script/Project_RPG."
# Internal key, name, description, staff motion, icon, power, cooldown, line length (0 for sphere),
# radius, target cap, stagger contribution.
SPELLS = (
    ("Mercy", "자비의 빛", "전방 12m의 적 하나를 공격합니다. 적중하면 6m 안에서 체력 비율이 가장 낮은 자신 또는 동료 한 명의 최대 체력 8%를 회복합니다.",
     "FireZone", "HealingCross", 32., 7., 1200., 55., 1, 0.),
    ("GuardianBell", "수호의 종", "주변 4.5m의 적을 공격합니다. 적중하면 자신과 6m 안의 동료에게 4초간 각자 최대 체력 8%의 보호막을 부여합니다.",
     "FrostWave", "Ring", 24., 14., 0., 450., 4, 0.),
    ("Judgment", "심판의 광선", "전방 15m의 적을 최대 네 명까지 관통해 피해를 주고 무력화를 누적합니다.",
     "IceSpear", "Impact_Star", 48., 4., 1500., 60., 4, 20.),
)


def require(value, reason):
    if not value:
        raise RuntimeError(reason)
    return value


def prop(obj, key):
    return obj.get_editor_property(key)


def assign(obj, **values):
    for key, value in values.items():
        obj.set_editor_property(key, value)
    return obj


def load(path):
    return require(ASSETS.load_asset(path), "Missing " + path)


def native(name):
    return require(ue.load_class(None, NATIVE + name), "Missing " + name)


def create(path, kind, factory):
    folder, name = path.rsplit("/", 1)
    return require(ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, kind, factory), path)


def data(path, kind):
    return create(path, kind, assign(ue.DataAssetFactory(), data_asset_class=kind))


def save(obj):
    require(ASSETS.save_loaded_asset(obj, only_if_is_dirty=False), "Save failed " + obj.get_path_name())


def skill(key, label, description, motion, icon, power, cooldown, length, radius, cap, stagger):
    tag = ue.GameplayTag()
    name = "Player.Ability.Skill.PilgrimCleric." + key
    require(tag.import_text(f'(TagName="{name}")') and name in tag.export_text(), name)
    montage = load(ANIM + motion)
    markers = [prop(event, "notify") for event in ue.AnimationLibrary.get_animation_notify_events(montage)]
    require(sum(isinstance(n, ue.AnimNotify_PlayMontageNotify) and str(prop(n, "notify_name")) == motion + "Release"
                for n in markers) == 1, "Invalid release " + motion)
    shape = ue.RPGHitQueryShape()
    shape_type = "LineSweep" if length else "Sphere"
    require(shape.import_text(f"(Type={shape_type},Radius={radius},Length={length or 1.})"), "Invalid shape " + key)
    blocked = ue.GameplayTagContainer()
    require(blocked.import_text('(GameplayTags=((TagName="Shared.Status.Death"),(TagName="Shared.Status.Invincible")))'),
            "Invalid combat status tags")
    rules = assign(ue.RPGHitQueryFilter(), max_results=cap, require_line_of_sight=True, blocked_target_tags=blocked)
    profile = ue.RPGHitQueryProfile(shape=shape, filter=rules)
    asset_name = "Pilgrim" + key
    paths = [ROOT + prefix + asset_name for prefix in ("DT_", "DA_Skill_", "GA_")]
    texture = load("/Game/Effects/Packs/RPGEffects/Textures/T_" + icon)
    return dict(key=asset_name, paths=paths, label=label, tag=tag, montage=montage, icon=texture,
                cooldown=cooldown, cap=cap, distance=(length or radius) + 250., profile=profile, stagger=stagger,
                row=dict(Name=asset_name, SkillName=asset_name, AttackPower=power, ToolTip=description, ManaCost=0.,
                         IdentityGainAmount=0., SkillIcon=texture.get_path_name()))


def author(spells, parent, identity, instant):
    bindings = []
    for spec in spells:
        dt_path, def_path, bp_path = spec["paths"]
        table = require(ASSETS.duplicate_asset(TABLE, dt_path), dt_path)
        values = json.dumps([spec["row"]], ensure_ascii=False)
        require(ue.DataTableFunctionLibrary.fill_data_table_from_json_string(table, values), "Table " + dt_path)
        definition = data(def_path, ue.RPGSkillDefinition)
        security = assign(prop(definition, "security_profile"), maximum_server_hit_distance=spec["distance"],
                          maximum_targets_per_query=spec["cap"], maximum_hits_per_activation=spec["cap"])
        assign(definition, skill_name=spec["label"], skill_tag=spec["tag"], skill_icon=spec["icon"],
               skill_montage=spec["montage"], base_cooldown=spec["cooldown"], default_execution_policy_class=instant,
               targeting_profile=spec["profile"], security_profile=security,
               contributions=assign(prop(definition, "contributions"), stagger=spec["stagger"]),
               skill_data_handle=ue.DataTableRowHandle(data_table=table, row_name=spec["key"]))
        bp = create(bp_path, ue.Blueprint, assign(ue.BlueprintFactory(), parent_class=parent))
        ue.BlueprintEditorLibrary.compile_blueprint(bp)
        ability = require(bp.generated_class(), "Compilation " + bp_path)
        assign(ue.get_default_object(ability), skill_definition=definition)
        bindings.append(ue.RPGPlayerClassSkill(definition=definition, ability_class=ability))
        for obj in (table, definition, bp):
            save(obj)
    cls = assign(data(CLASS, ue.RPGPlayerClassDefinition), class_id="PilgrimCleric", identity_ability=identity,
                 allowed_weapon_types=[ue.RPGGladiatorWeaponType.STAFF], skills=bindings, default_skill_slots=[])
    save(cls)
    tags = [s["tag"] for s in spells]
    acquired = [ue.RPGPlayerClassDevelopmentSkill(skill_tag=tag, save_data=ue.RPGSkillSaveData(
        skill_level=1, selected_refinement_indices=[-1, -1, -1])) for tag in tags]
    save(assign(data(PROFILE, ue.RPGPlayerClassDevelopmentProfile), class_definition=cls,
                acquired_skills=acquired, skill_slots=tags))


def verify(spells, parent, identity, instant):
    cls, profile = load(CLASS), load(PROFILE)
    entries = list(prop(cls, "skills"))
    require(str(prop(cls, "class_id")) == "PilgrimCleric" and not prop(cls, "default_skill_slots")
            and list(prop(cls, "allowed_weapon_types")) == [ue.RPGGladiatorWeaponType.STAFF]
            and prop(cls, "identity_ability") == identity and len(entries) == len(spells), "Class")
    tags = [s["tag"].export_text() for s in spells]
    require(prop(profile, "class_definition") == cls and [t.export_text() for t in prop(profile, "skill_slots")] == tags
            and [prop(v, "skill_tag").export_text() for v in prop(profile, "acquired_skills")] == tags, "Profile")
    check = [cls, profile]
    for entry, spec in zip(entries, spells):
        table, definition, bp = map(load, spec["paths"])
        handle = prop(definition, "skill_data_handle")
        limits = prop(definition, "security_profile")
        rows = json.loads(ue.DataTableFunctionLibrary.export_data_table_to_json_string(table))
        require(len(rows) == 1 and rows[0]["Name"] == spec["key"] and rows[0]["AttackPower"] == spec["row"]["AttackPower"]
                and prop(handle, "data_table") == table and str(prop(handle, "row_name")) == spec["key"]
                and prop(definition, "skill_tag").export_text() == spec["tag"].export_text()
                and prop(definition, "skill_montage") == spec["montage"] and prop(definition, "skill_icon") == spec["icon"]
                and prop(definition, "base_cooldown") == spec["cooldown"]
                and prop(definition, "default_execution_policy_class") == instant
                and prop(definition, "targeting_profile").export_text() == spec["profile"].export_text()
                and prop(limits, "maximum_targets_per_query") == prop(limits, "maximum_hits_per_activation") == spec["cap"]
                and prop(limits, "maximum_server_hit_distance") == spec["distance"]
                and prop(prop(definition, "contributions"), "stagger") == spec["stagger"]
                and prop(entry, "definition") == definition and prop(entry, "ability_class") == bp.generated_class()
                and bp.get_blueprint_parent_class() == parent
                and prop(ue.get_default_object(bp.generated_class()), "skill_definition") == definition, spec["key"])
        check.append(definition)
    registry = ue.AssetRegistryHelpers.get_asset_registry()
    assets = [registry.get_asset_by_object_path(obj.get_path_name()) for obj in check]
    settings = assign(ue.ValidateAssetsSettings(), validation_usecase=ue.DataValidationUsecase.SCRIPT, show_if_no_failures=False)
    issues, report = ue.get_editor_subsystem(ue.EditorValidatorSubsystem).validate_assets_with_settings(assets, settings)
    require(not issues and prop(report, "num_valid") == len(check), "Editor validation failed")
    ue.log("PILGRIM_CLERIC_VALIDATED class=PilgrimCleric skills=3 packages=11")


def main():
    spells = [skill(*params) for params in SPELLS]
    args = (spells, native("RPGPilgrimClassSkillAbility"), native("RPGPilgrimCompanionshipAbility"),
            native("RPGSkillExecutionPolicy_Instant"))
    raw = os.environ.get("RPG_PILGRIM_AUTHOR_ROOT")
    if raw:
        actual = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).absolute()
        require(Path(raw).is_absolute() and actual == Path(raw).absolute() and actual.resolve() != Path("C:/UE5/Project_RPG"),
                "Use a separate project folder")
        folder = actual / "Content" / ROOT.removeprefix("/Game/")
        require(folder.resolve() == folder.absolute() and (not folder.exists() or not any(folder.iterdir())),
                "Use a physical, empty output folder")
        author(*args)
    verify(*args)


if __name__ == "__main__":
    main()
