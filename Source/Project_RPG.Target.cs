// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class Project_RPGTarget : TargetRules
{
	public Project_RPGTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
#if UE_5_9_OR_LATER
		DefaultBuildSettings = BuildSettingsVersion.V8;
#else
		DefaultBuildSettings = BuildSettingsVersion.V7;
#endif
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("Project_RPG");

		//BuildEnvironment = TargetBuildEnvironment.Unique;
	}
}
