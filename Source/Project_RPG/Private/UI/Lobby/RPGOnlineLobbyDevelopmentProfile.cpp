#include "UI/Lobby/RPGOnlineLobbyDevelopmentProfile.h"
#include "Misc/CommandLine.h"

RPGOnlineLobbyDevelopmentProfile::FSelection RPGOnlineLobbyDevelopmentProfile::Resolve(
	const TCHAR* CommandLine, bool bDevelopmentUIEnabled)
{
	TArray<FString> Tokens, Switches;
	FCommandLine::Parse(CommandLine, Tokens, Switches);
	int32 Count = 0;
	FString Name;
	for (const FString& Switch : Switches)
	{
		FString Key, Value;
		if (!Switch.Split(TEXT("="), &Key, &Value)) Key = Switch;
		if (!Key.Equals(TEXT("RPGDungeonProfile"), ESearchCase::IgnoreCase)) continue;
		++Count;
		Name = Value.TrimQuotes();
	}
	if (Count == 0) return {};
	if (Count != 1) return {false, TEXT("ambiguous_development_dungeon_profile")};
	if (!bDevelopmentUIEnabled) return {false, TEXT("development_dungeon_profile_disabled")};
	if (Name.Equals(TEXT("Intro3Duo"), ESearchCase::CaseSensitive))
	{
		// Recruitment and leader departure use the dungeon menu. Solo practice
		// entry would try to depart before the other member joins.
		FSelection Selection;
		Selection.bIntro3Duo = true;
		Selection.MinimumPartySize = 2;
		return Selection;
	}
	const bool bCoop = Name.Equals(TEXT("FirstBossCoop"), ESearchCase::CaseSensitive);
	if (bCoop || Name.Equals(TEXT("FirstBossDuo"), ESearchCase::CaseSensitive)
		|| Name.Equals(TEXT("FirstBossParty"), ESearchCase::CaseSensitive))
	{
		FSelection Selection;
		Selection.bFirstBossOnly = true;
		Selection.bAllowPartyHard = bCoop;
		Selection.MinimumPartySize = Name == TEXT("FirstBossParty") ? 3 : 2;
		return Selection;
	}
	if (Name.Equals(TEXT("Intro1"), ESearchCase::CaseSensitive)) return {true, {}, true};
	if (Name.Equals(TEXT("Intro2"), ESearchCase::CaseSensitive)) return {true, {}, true, true};
	if (Name.Equals(TEXT("ChapterOne"), ESearchCase::CaseSensitive)) return {true, {}, true, true, true, true};
	if (Name.Equals(TEXT("Intro3"), ESearchCase::CaseSensitive)) return {true, {}, true, true, true};
	if (!Name.Equals(TEXT("Training"), ESearchCase::CaseSensitive))
		return {false, TEXT("unknown_development_dungeon_profile")};
	return {true, {}};
}
