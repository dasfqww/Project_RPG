using ProjectRpg.Backend.Data;
using ProjectRpg.Backend.Domain;

internal static class ProgressionCases
{
    public static async Task RunAsync()
    {
        VerifyProfileSelection();
        VerifyLocalMenus();
        InMemoryGameRepository game = new();
        const string steam = "76561198000000991", server = "progression-server", worker = "progression-worker";
        DateTimeOffset now = DateTimeOffset.UtcNow;
        await game.UpsertAccountAsync(new(steam, steam, false, false), now, default);
        GameCharacter character = await game.CreateCharacterAsync(steam, "ProgressionHero", now, default);
        Guid id = character.CharacterId;
        async Task<CharacterProgressionState> Read(Guid? target = null) =>
            await game.LoadProgressionAsync(target ?? id, now, default) ?? throw new Exception("Missing new-character progression.");

        async Task<DungeonSession> Start(string dungeon, string difficulty = "Normal", Guid? target = null)
        {
            now = now.AddSeconds(10);
            DungeonSession session = await game.CreateDungeonSessionAsync(steam, target ?? id, dungeon, difficulty, now, now.AddHours(1), default);
            await game.AssignDungeonServerAsync(session.DungeonSessionId, server, "127.0.0.1:7777", now, now.AddHours(1), default);
            return await game.StartDungeonSessionAsync(session.DungeonSessionId, server, now, now.AddHours(1), default);
        }

        async Task Queue(DungeonSession session, string version = FirstSliceProgression.RewardVersion)
        {
            await game.EnqueueDungeonRewardSettlementAsync(session.DungeonSessionId, server, version,
                new string('a', 64), [], [], now, default);
            Require((await game.ClaimNextDungeonRewardSettlementAsync(worker, now, now.AddMinutes(5), default))
                ?.DungeonSessionId == session.DungeonSessionId, "Worker must claim the expected settlement.");
        }

        async Task Clear(string dungeon, string difficulty = "Normal", string version = FirstSliceProgression.RewardVersion,
            Guid? target = null)
        {
            DungeonSession session = await Start(dungeon, difficulty, target);
            await Queue(session, version);
            await game.CompleteDungeonRewardSettlementAsync(session.DungeonSessionId, worker, now, default);
        }

        CharacterProgressionState state = await Read();
        GameCharacter secondCharacter = await game.CreateCharacterAsync(steam, "SecondProgressionHero", now, default);
        const string otherSteam = "76561198000000992";
        await game.UpsertAccountAsync(new(otherSteam, otherSteam, false, false), now, default);
        GameCharacter otherCharacter = await game.CreateCharacterAsync(otherSteam, "OtherProgressionHero", now, default);
        IReadOnlyDictionary<Guid, CharacterProgressionSummary> roster = await game.GetStoredProgressionSummariesAsync(steam, default);
        Require(roster.Count == 2 && roster[id].ClassId == FirstSliceProgression.ClassId && roster[id].Level == 1
            && roster[secondCharacter.CharacterId].Level == 1 && !roster.ContainsKey(otherCharacter.CharacterId),
            "Stored roster summaries must separate characters and exclude another Steam account.");
        Require((await game.GetStoredProgressionSummariesAsync("unowned", default)).Count == 0,
            "An account without characters must receive no summaries.");
        Require(CharacterProgressionSummary.FromStored(id, null) == CharacterProgressionSummary.Missing
            && CharacterProgressionSummary.FromStored(Guid.NewGuid(), state) == CharacterProgressionSummary.Unavailable
            && CharacterProgressionSummary.FromStored(id, state with { Experience = 3 }) == CharacterProgressionSummary.Unavailable
            && CharacterProgressionSummary.FromStored(id, state with { ClassId = "RPGPlayerClassDefinition:Unknown" }) == CharacterProgressionSummary.Unavailable,
            "Missing, invalid, foreign and unsupported saves must not be presented as fresh level-one characters.");
        CharacterProgressionState draft = FirstSliceProgression.Copy(state) with { ClassId = FirstSliceProgression.LegacyClassId };
        Require(CharacterProgressionSummary.FromStored(id, draft).ClassId == FirstSliceProgression.ClassId
            && draft.ClassId == FirstSliceProgression.LegacyClassId && draft.Revision == state.Revision,
            "Display normalization must not migrate or advance the stored record.");
        CharacterProgressionState migrated = FirstSliceProgression.MigrateStoredState(draft);
        Require(migrated.ClassId == FirstSliceProgression.ClassId && migrated.Revision == draft.Revision + 1
            && migrated.Experience == draft.Experience && migrated.Skills.Count == draft.Skills.Count
            && FirstSliceProgression.MigrateStoredState(migrated).Revision == migrated.Revision,
            "The known draft class ID must migrate once without resetting growth.");
        bool unknownRejected = false;
        try { FirstSliceProgression.MigrateStoredState(draft with { ClassId = "RPGPlayerClassDefinition:Unknown" }); }
        catch (ProgressionConflictException) { unknownRejected = true; }
        Require(unknownRejected, "Unknown class IDs must not be redirected to the greatsword class.");
        Require(state.Experience == 0 && FirstSliceProgression.TotalSP(state) == 0
            && state.Skills.Count == 2 && !FirstSliceProgression.IdentityUnlocked(state), "Creation recipe must not unlock later growth.");
        Require(await game.LoadProgressionAsync(Guid.NewGuid(), now, default) is null, "A missing save must not become a fresh character.");
        Require(!FirstSliceProgression.CanEnter(state, FirstSliceProgression.Intro1, "Normal")
            && !FirstSliceProgression.CanEnter(state, FirstSliceProgression.Boss, "Hard"), "Progression content must enforce prerequisites.");

        DungeonSession training = await Start(FirstSliceProgression.Training);
        await Reject(() => game.CommitSkillConfigurationAsync(id, steam,
            new(Guid.NewGuid(), state.Revision, state.Skills, state.SkillSlots), now, default), "active_dungeon_configuration_locked");
        await Queue(training);
        Require((await Read()).Experience == 0, "Pending/processing settlement is not earned experience.");
        await game.CompleteDungeonRewardSettlementAsync(training.DungeonSessionId, worker, now, default);
        Require((await game.GetStoredProgressionSummariesAsync(steam, default))[id].Level == 1
            && (await game.GetStoredProgressionSummariesAsync(steam, default))[id].Level == 1,
            "Roster reads must not reconcile a pending growth award.");
        state = await Read();
        Require(state.Experience == 100 && FirstSliceProgression.TotalSP(state) == 3
            && state.Skills.Count == 3 && FirstSliceProgression.IdentityUnlocked(state), "Training must unlock identity and whirlwind once.");
        roster = await game.GetStoredProgressionSummariesAsync(steam, default);
        Require(roster[id].Level == 2 && roster[secondCharacter.CharacterId].Level == 1,
            "Stored summaries must reflect one character's confirmed growth without leveling its sibling.");
        Require((await Read()).Revision == state.Revision && (await Read()).Experience == 100, "Repeated reads must not duplicate XP.");
        Require(state.SkillSlots[2] == "", "Acquisition must preserve deliberately empty slots.");
        ((string[])state.Skills[0].Tripods)[0] = "ForgedMutation";
        Require((await Read()).Skills[0].Tripods[0] == "", "Returned arrays must not mutate stored progression.");

        await Clear(FirstSliceProgression.Training, version: "unrelated_reward_v1");
        Require((await Read()).Experience == 100, "An unrelated reward version must not grant first-slice XP.");
        await Clear(FirstSliceProgression.Intro1);
        CharacterProgressionState beforeWave = await Read();
        ProgressionSkill wave = new(FirstSliceProgression.SwordWave, 1, ["", ""]);
        await Reject(() => game.CommitSkillConfigurationAsync(id, steam,
            new(Guid.NewGuid(), beforeWave.Revision, [.. beforeWave.Skills, wave], beforeWave.SkillSlots), now, default),
            "invalid_acquired_skills");
        await Clear(FirstSliceProgression.Intro2);
        state = await Read();
        Require(state.Skills.Single(skill => skill.SkillTag == wave.SkillTag).Level == 1
            && state.SkillSlots.SequenceEqual(beforeWave.SkillSlots), "Intro2 grants Sword Wave without editing slots.");
        await Reject(() => game.CommitSkillConfigurationAsync(id, steam,
            new(Guid.NewGuid(), state.Revision, beforeWave.Skills, state.SkillSlots), now, default), "invalid_acquired_skills");
        await Reject(() => game.CommitSkillConfigurationAsync(id, steam,
            new(Guid.NewGuid(), state.Revision, state.Skills.Select(skill => skill.SkillTag == wave.SkillTag
                ? skill with { Level = 4, Tripods = ["WideArea", ""] } : skill).ToArray(), state.SkillSlots), now, default),
            "invalid_tripod_selection");
        await Clear(FirstSliceProgression.Intro3);
        state = await Read();
        ProgressionSkill quick = new(FirstSliceProgression.QuickSlash, 1, ["", ""]);
        Require(state.Experience == 400 && state.Skills.Count == 6 && FirstSliceProgression.TotalSP(state) == 12
            && state.Skills.Single(skill => skill.SkillTag == quick.SkillTag).Level == 1 && state.SkillSlots[5] == "",
            "The three intro milestones must produce the documented basic build budget.");
        Require(FirstSliceProgression.CanEnter(state, FirstSliceProgression.Boss, "Normal")
            && !FirstSliceProgression.CanEnter(state, FirstSliceProgression.Boss, "Hard"), "Normal and hard must unlock separately.");

        string FirstChoice(string tag) => tag switch
        {
            FirstSliceProgression.Assault => "LongReach", FirstSliceProgression.Charge => "FullCharge",
            FirstSliceProgression.Whirlwind => "Mobile", FirstSliceProgression.Jump => "WideArea", _ => throw new Exception()
        };
        ProgressionSkill[] baseline = state.Skills.Select(skill => skill.SkillTag == wave.SkillTag || skill.SkillTag == quick.SkillTag ? skill : skill with
            { Level = 4, Tripods = new[] { FirstChoice(skill.SkillTag), "" } }).ToArray();
        string[] slots = baseline.Select(skill => skill.SkillTag).Concat(Enumerable.Repeat("", 8 - baseline.Length)).ToArray();
        SkillConfigurationCommand command = new(Guid.NewGuid(), state.Revision, baseline, slots);
        await Reject(() => game.CommitSkillConfigurationAsync(id, "different-owner", command, now, default), "character_not_owned");
        await Reject(() => game.CommitSkillConfigurationAsync(id, steam,
            command with { Skills = baseline.Select(skill => skill with { Level = 7 }).ToArray() }, now, default), "invalid_sp_or_skill_slots");
        await Reject(() => game.CommitSkillConfigurationAsync(id, steam,
            command with { Skills = baseline.Select(skill => skill with { Tripods = new[] { "Unknown", "" } }).ToArray() }, now, default), "invalid_tripod_selection");
        await Reject(() => game.CommitSkillConfigurationAsync(id, steam,
            command with { SkillSlots = Enumerable.Repeat(FirstSliceProgression.Charge, 8).ToArray() }, now, default), "invalid_sp_or_skill_slots");
        CharacterProgressionState saved = await game.CommitSkillConfigurationAsync(id, steam, command, now, default);
        Require((await Read()).SkillSlots[4] == wave.SkillTag && (await Read()).SkillSlots[5] == quick.SkillTag,
            "Fifth and sixth skills must round-trip through the saved loadout.");
        CharacterProgressionState old = saved with
        {
            Skills = saved.Skills.Where(skill => skill.SkillTag != wave.SkillTag && skill.SkillTag != quick.SkillTag).ToArray(),
            SkillSlots = ["", FirstSliceProgression.Charge, "", FirstSliceProgression.Jump, "", "", "", ""]
        };
        CharacterProgressionState backfilled = FirstSliceProgression.MigrateStoredState(old);
        Require(CharacterProgressionSummary.FromStored(id, old).State == "Available"
            && backfilled.Revision == old.Revision + 1 && backfilled.SkillSlots.SequenceEqual(old.SkillSlots)
            && FirstSliceProgression.UsedSP(backfilled) == FirstSliceProgression.UsedSP(old)
            && backfilled.Skills.Take(old.Skills.Count).Zip(old.Skills).All(pair => pair.First.SkillTag == pair.Second.SkillTag
                && pair.First.Level == pair.Second.Level && pair.First.Tripods.SequenceEqual(pair.Second.Tripods))
            && backfilled.Skills.Skip(old.Skills.Count).Select(skill => skill.SkillTag).SequenceEqual([wave.SkillTag, quick.SkillTag])
            && backfilled.Skills.Skip(old.Skills.Count).All(skill => skill.Level == 1)
            && FirstSliceProgression.MigrateStoredState(backfilled).Revision == backfilled.Revision,
            "Legacy clears must acquire missing expansion skills once while preserving investments and slot positions.");
        Require(FirstSliceProgression.UsedSP(saved) == 12 && saved.Revision == state.Revision + 1, "Valid 4/4/4/4 configuration must persist.");
        Require((await game.CommitSkillConfigurationAsync(id, steam, command, now, default)).Revision == saved.Revision,
            "Exact request replay must return its original receipt.");
        await Reject(() => game.CommitSkillConfigurationAsync(id, steam,
            command with { SkillSlots = Enumerable.Repeat("", 8).ToArray() }, now, default), "idempotency_conflict");
        await Reject(() => game.CommitSkillConfigurationAsync(id, steam,
            command with { RequestId = Guid.NewGuid() }, now, default), "stale_progression_revision");

        DungeonSession failed = await Start(FirstSliceProgression.Boss);
        await game.FinishDungeonSessionAsync(failed.DungeonSessionId, server, DungeonSessionState.Failed, now, default);
        Require((await Read()).Experience == 400, "A failed dungeon must not grant XP or unlock hard.");
        await Clear(FirstSliceProgression.Boss);
        state = await Read();
        Require(state.Experience == 500 && FirstSliceProgression.CanEnter(state, FirstSliceProgression.Boss, "Hard")
            && FirstSliceProgression.UsedSP(state) == 12, "Growth must preserve saved skill investments and unlock hard after normal.");
        Require(state.Skills.Count == 7 && state.Skills[^1].SkillTag == FirstSliceProgression.CounterSlash
            && state.Skills[^1].Level == 1 && state.SkillSlots[6] == "", "Normal boss must grant an unslotted Counter Slash.");
        long currentRevision = state.Revision;
        Require((await game.CommitSkillConfigurationAsync(id, steam, command, now, default)).Revision == saved.Revision
            && (await Read()).Revision == currentRevision, "Old receipt replay must not overwrite newer earned progression.");

        for (int i = 0; i < 8; i++) { await Clear(FirstSliceProgression.Boss); await Read(); }
        state = await Read();
        Require(state.Experience == 900 && FirstSliceProgression.Level(state) == 10 && FirstSliceProgression.TotalSP(state) == 18,
            "Experience and SP must stop at the first-slice cap.");
        ProgressionSkill[] focused = state.Skills.Select(skill => skill.SkillTag == FirstSliceProgression.Charge
            ? skill with { Level = 7, Tripods = new[] { "FullCharge", "PartBreak" } } : skill).ToArray();
        state = await game.CommitSkillConfigurationAsync(id, steam,
            new(Guid.NewGuid(), state.Revision, focused, slots), now, default);
        Require(FirstSliceProgression.UsedSP(state) == 18, "The documented 7/4/4/4 build must fit exactly.");
        await Clear(FirstSliceProgression.Boss, "Hard");
        state = await Read();
        Require(state.Experience == 900 && (state.Milestones & 32) != 0 && FirstSliceProgression.UsedSP(state) == 18
            && state.Skills.Count == 8 && state.Skills[^1].SkillTag == FirstSliceProgression.RetreatSlash
            && state.Skills[^1].Level == 1 && state.SkillSlots[7] == "",
            "Hard unlock must persist at XP cap without discarding the configuration.");

        slots[6] = FirstSliceProgression.CounterSlash;
        slots[7] = FirstSliceProgression.RetreatSlash;
        var expanded = state.Skills;
        long expected = state.Revision;
        async Task<bool> Race()
        {
            try { await game.CommitSkillConfigurationAsync(id, steam, new(Guid.NewGuid(), expected, expanded, slots), now, default); return true; }
            catch (ProgressionConflictException exception) when (exception.Message == "stale_progression_revision") { return false; }
        }
        bool[] outcomes = await Task.WhenAll(Task.Run(Race), Task.Run(Race));
        Require(outcomes.Count(success => success) == 1 && (await Read()).Revision == expected + 1,
            "Concurrent updates to one revision must have exactly one winner.");
        Require((await Read()).SkillSlots.SequenceEqual(slots), "All eight skills must survive saving and reloading.");

        var local = CharacterCreationCatalog.LocalDevelopment;
        var recipe = local.Resolve(BowArcherProgression.ClassId) ?? throw new InvalidOperationException("Missing local archer.");
        Require(local.Options.Single(option => option.ClassId == recipe.Option.ClassId) is { FamilyId: "Hunter", FamilyName: "헌터" }
            && local.Resolve(null) == CharacterCreationCatalog.Default && local.Resolve(FirstSliceProgression.LegacyClassId) is null
            && CharacterCreationCatalog.Standard.Resolve(recipe.Option.ClassId) is null,
            "Local archer creation must not change the standard menu or legacy default.");
        Guid bow = (await game.CreateCharacterAsync(steam, "ArcherHero", now, default, recipe)).CharacterId;
        var archer = await Read(bow);
        string[] initial = [BowArcherProgression.RetreatShot, BowArcherProgression.RapidShot, "", "", "", "", "", ""];
        Require(archer.ClassId == BowArcherProgression.ClassId && archer.ProfileId == BowArcherProgression.ProfileId
            && archer.Skills.Count == 2 && !FirstSliceProgression.IdentityUnlocked(archer)
            && archer.SkillSlots.SequenceEqual(initial) && FirstSliceProgression.TotalSP(archer) == 0,
            "An archer must start with only Retreat Shot and Rapid Shot.");
        await Clear(FirstSliceProgression.Training, target: bow);
        archer = await Read(bow);
        Require(FirstSliceProgression.IdentityUnlocked(archer) && FirstSliceProgression.TotalSP(archer) == 3
            && archer.Skills.Count == 3 && archer.Skills[2].SkillTag == BowArcherProgression.PiercingShot
            && archer.SkillSlots.SequenceEqual(initial), "Training must unlock Focus Aim and unslotted Piercing Shot.");
        await Clear(FirstSliceProgression.Intro1, target: bow);
        archer = await Read(bow);
        Require(archer.Skills.Count == 4 && archer.Skills[3].SkillTag == BowArcherProgression.SnareTrap
            && archer.SkillSlots.SequenceEqual(initial), "Intro 1 must unlock unslotted Snare Trap.");
        var bowCommand = new SkillConfigurationCommand(Guid.NewGuid(), archer.Revision,
            archer.Skills.Select(skill => skill.SkillTag == BowArcherProgression.PiercingShot ? skill with { Level = 4 } : skill).ToArray(),
            [.. archer.Skills.Select(skill => skill.SkillTag), "", "", "", ""]);
        await Reject(() => game.CommitSkillConfigurationAsync(bow, steam, bowCommand with
        {
            Skills = [new(FirstSliceProgression.Charge, 1, ["", ""]), .. archer.Skills.Skip(1)]
        }, now, default), "invalid_acquired_skills");
        await Reject(() => game.CommitSkillConfigurationAsync(bow, steam, bowCommand with
        {
            Skills = [.. archer.Skills.Take(2), new(BowArcherProgression.PiercingShot, 4, ["FullCharge", ""]), archer.Skills[3]]
        }, now, default), "invalid_tripod_selection");
        var bowSaved = await game.CommitSkillConfigurationAsync(bow, steam, bowCommand, now, default);
        foreach (string dungeon in new[] { FirstSliceProgression.Intro2, FirstSliceProgression.Intro3, FirstSliceProgression.Boss })
        {
            Require(FirstSliceProgression.CanEnter(archer, dungeon, "Normal"), "Expected archer progression prerequisite.");
            await Clear(dungeon, target: bow);
            archer = await Read(bow);
        }
        Require(archer.Experience == 500 && archer.Skills.Count == 4 && FirstSliceProgression.UsedSP(archer) == 3
            && archer.SkillSlots.SequenceEqual(bowCommand.SkillSlots) && archer.Revision == bowSaved.Revision + 3
            && (await game.GetStoredProgressionSummariesAsync(steam, default))[bow].ClassId == archer.ClassId
            && (await Read()).SkillSlots.SequenceEqual(slots),
            "Archer growth must preserve SP and slots through the boss without awarding sword skills or changing a sibling.");

        await VerifyJob("SpearShieldKnight", "Warrior", [
            "Player.Ability.Skill.SpearShield.Advance", "Player.Ability.Skill.SpearShield.Counter",
            "Player.Ability.Skill.SpearShield.Flurry", "Player.Ability.Skill.SpearShield.Barrier"], [4, 4, 4, 4]);
        await VerifyJob("Elementalist", "Mage", [
            "Player.Ability.Skill.Elementalist.FrostWave", "Player.Ability.Skill.Elementalist.FireZone",
            "Player.Ability.Skill.Elementalist.IceSpear"], [7, 4, 1]);
        await VerifyJob("PilgrimCleric", "Mage", [
            "Player.Ability.Skill.PilgrimCleric.Mercy", "Player.Ability.Skill.PilgrimCleric.GuardianBell",
            "Player.Ability.Skill.PilgrimCleric.Judgment"], [7, 4, 1]);
        Require((await Read(bow)).SkillSlots.SequenceEqual(bowCommand.SkillSlots)
            && (await Read()).SkillSlots.SequenceEqual(slots), "Sibling loadouts changed after local class progression.");
        Console.WriteLine("CharacterProgression: creation, settlement authority/deduplication, unlocks, save ownership, SP/tripods/slots, replay, failure, cap and concurrent revision checks passed.");

        async Task VerifyJob(string job, string family, string[] tags, int[] levels)
        {
            string classId = $"RPGPlayerClassDefinition:{job}";
            var choice = local.Resolve(classId) ?? throw new InvalidOperationException($"Missing {job} recipe.");
            Guid hero = (await game.CreateCharacterAsync(steam, job, now, default, choice)).CharacterId;
            var current = await Read(hero);
            string[] starting = [tags[0], tags[1], "", "", "", "", "", ""];
            Require(choice.Option.FamilyId == family && current.ClassId == classId && current.ProfileId == $"FirstSlice.{job}.v1"
                && !FirstSliceProgression.IdentityUnlocked(current) && FirstSliceProgression.TotalSP(current) == 0
                && current.Skills.Select(s => s.SkillTag).SequenceEqual(tags.Take(2)) && current.SkillSlots.SequenceEqual(starting),
                $"Unexpected {job} initial growth.");
            foreach (var dungeon in new[] { FirstSliceProgression.Training, FirstSliceProgression.Intro1,
                FirstSliceProgression.Intro2, FirstSliceProgression.Intro3 })
            {
                Require(FirstSliceProgression.CanEnter(current, dungeon, "Normal"), $"Locked {job} practice.");
                await Clear(dungeon, target: hero);
                current = await Read(hero);
                int count = dungeon == FirstSliceProgression.Training ? 3 : tags.Length;
                Require(FirstSliceProgression.IdentityUnlocked(current) && current.SkillSlots.SequenceEqual(starting)
                    && current.Skills.Select(s => s.SkillTag).SequenceEqual(tags.Take(count)),
                    $"Incorrect {job} unlocks or implicit hotbar changes after {dungeon}.");
            }
            Require(current.Experience == 400 && FirstSliceProgression.TotalSP(current) == 12
                && FirstSliceProgression.CanEnter(current, FirstSliceProgression.Boss, "Normal"), $"Invalid {job} boss readiness.");
            string[] hotbar = Enumerable.Repeat("", 8).ToArray();
            Array.Copy(tags, 0, hotbar, hotbar.Length - tags.Length, tags.Length);
            var edit = new SkillConfigurationCommand(Guid.NewGuid(), current.Revision,
                current.Skills.Select((s, i) => s with { Level = levels[i] }).ToArray(), hotbar);
            await Reject(() => game.CommitSkillConfigurationAsync(hero, otherSteam, edit, now, default), "character_not_owned");
            await Reject(() => game.CommitSkillConfigurationAsync(hero, steam, edit with
            {
                Skills = [new(BowArcherProgression.RapidShot, 1, ["", ""]), .. edit.Skills.Skip(1)]
            }, now, default), "invalid_acquired_skills");
            await Reject(() => game.CommitSkillConfigurationAsync(hero, steam, edit with
            {
                Skills = [edit.Skills[0] with { Tripods = ["FullCharge", ""] }, .. edit.Skills.Skip(1)]
            }, now, default), "invalid_tripod_selection");
            var committed = await game.CommitSkillConfigurationAsync(hero, steam, edit, now, default);
            var replay = await game.CommitSkillConfigurationAsync(hero, steam, edit, now, default);
            Require(committed.Revision == current.Revision + 1 && replay.Revision == committed.Revision, $"Duplicate {job} commit.");
            await Clear(FirstSliceProgression.Boss, target: hero);
            var restored = await Read(hero);
            Require(restored.Experience == 500 && restored.Revision == committed.Revision + 1
                && FirstSliceProgression.UsedSP(restored) == 12 && restored.SkillSlots.SequenceEqual(hotbar)
                && restored.Skills.Select(s => s.Level).SequenceEqual(levels)
                && (await game.GetStoredProgressionSummariesAsync(steam, default))[hero].ClassId == classId,
                $"{job} must retain its class, skills and hotbar across settlement and reload.");
        }
    }

    private static void VerifyLocalMenus()
    {
        string[] ids = [BowArcherProgression.ClassId, SpearShieldKnightProgression.ClassId,
            ElementalistProgression.ClassId, PilgrimClericProgression.ClassId];
        for (int mask = 0; mask < (1 << ids.Length); mask++)
        {
            var menu = CharacterCreationCatalog.SelectLocal((mask & 1) != 0, (mask & 2) != 0,
                (mask & 4) != 0, (mask & 8) != 0);
            var allowed = ids.Where((_, i) => (mask & (1 << i)) != 0).Prepend(FirstSliceProgression.ClassId).ToArray();
            Require(menu.Options.Select(option => option.ClassId).SequenceEqual(allowed)
                && menu.Resolve(null) == CharacterCreationCatalog.Default && menu.Resolve(FirstSliceProgression.LegacyClassId) is null
                && ids.All(id => (menu.Resolve(id) is not null) == allowed.Contains(id) && menu.Resolve(id.ToLowerInvariant()) is null),
                "Local job flags must independently control both menu visibility and exact creation IDs.");
        }
    }

    private static void VerifyProfileSelection()
    {
        var other = new CharacterProgressionProfile("Test.Profile", "Test.Class", null,
            skillPoints: [0, 4], levelCosts: [0, 4], refinementLevels: [2, 2], identityMilestone: 2,
            skills: [new("Test.Start", 0, [["Test.Choice"], []]), new("Test.Unlock", 1, [[], []])]);
        var profiles = new CharacterProgressionProfiles(GreatSwordProgression.Rules, other);
        var initial = other.Create(Guid.NewGuid());
        var rules = profiles.Resolve(initial);
        Require(rules.TryCredit(initial, FirstSliceProgression.Training, "Normal", FirstSliceProgression.RewardVersion,
            out var trained) && rules.TotalSP(trained) == 4 && !rules.IdentityUnlocked(trained)
            && trained.Skills.Select(skill => skill.SkillTag).SequenceEqual(["Test.Start", "Test.Unlock"]),
            "Settlement must use the saved class's unlocks, SP and identity milestone.");
        var saved = rules.Configure(trained, new(Guid.NewGuid(), trained.Revision,
            [new("Test.Start", 2, ["Test.Choice", ""]), trained.Skills[1]], trained.SkillSlots));
        Require(rules.UsedSP(saved) == 4 && rules.MigrateStoredState(saved).Revision == saved.Revision,
            "The second class must retain its own level cost and refinement on reload.");
        foreach (var invalid in new[] { initial with { ProfileId = FirstSliceProgression.ProfileId },
                     initial with { ClassId = FirstSliceProgression.LegacyClassId } })
        {
            try { profiles.Resolve(invalid, allowLegacy: true); }
            catch (ProgressionConflictException error) when (error.Message == "invalid_progression_state") { continue; }
            throw new InvalidOperationException("A class/profile mismatch selected another class's rules.");
        }
    }

    private static void Require(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }

    private static async Task Reject(Func<Task> action, string code)
    {
        try { await action(); }
        catch (ProgressionConflictException exception) when (exception.Message == code) { return; }
        throw new InvalidOperationException("Expected progression rejection: " + code);
    }
}
