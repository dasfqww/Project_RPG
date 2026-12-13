"""Verify reciprocal Fire Bolt casts on two Enhanced Input clients and an Iris server.

Run with the UE 5.9 Python interpreter after building the editor and installing the
local Elementalist motions. Only the server prepares equipment and hostile targets.
"""
from pathlib import Path

from RunSpearShieldNetwork import ROOT, fingerprints, run_network

OUT = ROOT / "Saved/BuildChecks/Mage1Test"
PROBE = ROOT / "Source/Project_RPG/Private/Tests/RPGElementalistNetwork.cpp"


def elementalist_inputs(project):
    required = ("Assets/Weapons/Elementalist/SM_TrainingStaff.uasset",
                "Blueprints/Weapon/BP_PlayerStaff.uasset",
                "Blueprints/GameData/Item/Weapons/DA_Item_TrainingStaff.uasset",
                "Blueprints/Character/Player/Input/IMC_Staff.uasset",
                "Blueprints/Character/Player/Input/DA_InputConfig.uasset",
                "Blueprints/Character/Player/Anim/AnimLayer/AnimLayer_Elementalist.uasset",
                "Blueprints/Character/Player/Anim/AnimLayer/MasterAnimLayer_Elementalist.uasset",
                "LocalRPGAnimations/Elementalist/Attack/AM_FireBolt.uasset",
                "LocalRPGAnimations/Elementalist/BS_ElementalistNormalPack.uasset")
    sources = (PROBE.with_name("RPGElementalistFixture.h"), Path(__file__))
    hashes = fingerprints(project, PROBE, sources, required)
    missing = [file for file in required if Path(file).name not in hashes]
    if missing:
        raise RuntimeError(f"Missing staff or local Elementalist assets {missing}")
    return hashes


if __name__ == "__main__":
    raise SystemExit(run_network(probe=PROBE, output=OUT, name="Elementalist", inputs=elementalist_inputs))
