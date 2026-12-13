"""Verify reciprocal Elementalist spells and actions on two Enhanced Input clients and an Iris server.

Run with the UE 5.9 Python interpreter after building the editor and installing the
local Elementalist motions. Only the server prepares equipment and hostile targets.
"""
from pathlib import Path

from RunSpearShieldNetwork import ROOT, fingerprints, run_network

OUT = ROOT / "Saved/BuildChecks/Mage2Test"
PROBE = ROOT / "Source/Project_RPG/Private/Tests/RPGElementalistNetwork.cpp"


def elementalist_inputs(project):
    required = ("Assets/Weapons/Elementalist/SM_TrainingStaff.uasset",
                "Blueprints/Weapon/BP_PlayerStaff.uasset",
                "Blueprints/GameData/Item/Weapons/DA_Item_TrainingStaff.uasset",
                "Blueprints/Character/Player/Abilities/GA_Player_TargetLock.uasset",
                "Blueprints/Character/Player/Input/IMC_TargetLock.uasset",
                "Blueprints/Character/Player/Input/IMC_Staff.uasset",
                "Blueprints/Character/Player/Input/DA_InputConfig.uasset",
                "Blueprints/Character/Player/Input/IA_FrostWave.uasset",
                "Blueprints/Character/Player/Input/IA_FireZone.uasset",
                "Blueprints/Character/Player/Input/IA_IceSpear.uasset",
                "Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_Elementalist.uasset",
                "Blueprints/Character/Player/Anim/AnimLayer/MasterAnimLayer_Elementalist.uasset",
                "LocalRPGAnimations/Elementalist/Attack/AM_FireBolt.uasset",
                "LocalRPGAnimations/Elementalist/Attack/AM_FrostWave.uasset",
                "LocalRPGAnimations/Elementalist/Attack/AM_FireZone.uasset",
                "LocalRPGAnimations/Elementalist/Attack/AM_IceSpear.uasset",
                "LocalRPGAnimations/Elementalist/BS_ElementalistNormalPack.uasset",
                "LocalRPGAnimations/Elementalist/Directional/BS_ElementalistDirectionalPack.uasset",
                "LocalRPGAnimations/Elementalist/Actions/DA_ElementalistActions.uasset",
                "LocalRPGAnimations/Elementalist/Actions/AM_ElementalistDraw.uasset",
                "LocalRPGAnimations/Elementalist/Actions/AM_ElementalistStow.uasset",
                "LocalRPGAnimations/Elementalist/Actions/AM_ElementalistRoll.uasset")
    sources = (PROBE.with_name("RPGElementalistFixture.h"), Path(__file__))
    hashes = fingerprints(project, PROBE, sources, (*required, "LocalRPGAnimations/Elementalist/**/*.uasset"))
    missing = [file for file in required if Path(file).name not in hashes]
    if missing:
        raise RuntimeError(f"Missing staff or local Elementalist assets {missing}")
    return hashes


if __name__ == "__main__":
    raise SystemExit(run_network(probe=PROBE, output=OUT, name="Elementalist", inputs=elementalist_inputs))
