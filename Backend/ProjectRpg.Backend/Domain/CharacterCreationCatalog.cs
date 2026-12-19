using System.Text.Json;

namespace ProjectRpg.Backend.Domain;

public sealed record CharacterCreationOption(string ClassId, string DisplayName, string Description,
    string FamilyId, string FamilyName);

// Classification is presentation data. Membership alone never unlocks a creation recipe.
public sealed record ClassFamily(string Id, string Name)
{
    private sealed record Entry(string Id, string Name, string[] Jobs);
    private static readonly Dictionary<string, ClassFamily> ByClass = Load();

    public static ClassFamily? Find(string classId) => ByClass.GetValueOrDefault(classId);

    private static Dictionary<string, ClassFamily> Load()
    {
        using var stream = typeof(ClassFamily).Assembly.GetManifestResourceStream("Domain.ClassFamilies.json")
            ?? throw new InvalidDataException("Missing class families.");
        var entries = JsonSerializer.Deserialize<Entry[]>(stream, JsonSerializerOptions.Web)
            ?? throw new InvalidDataException("Empty class families.");
        Dictionary<string, ClassFamily> result = new(StringComparer.Ordinal);
        HashSet<string> ids = new(StringComparer.OrdinalIgnoreCase);
        foreach (var entry in entries)
        {
            if (string.IsNullOrWhiteSpace(entry.Id) || !ids.Add(entry.Id) || string.IsNullOrWhiteSpace(entry.Name)
                || entry.Jobs is not { Length: > 0 })
                throw new InvalidDataException("Invalid or duplicate class family.");
            var family = new ClassFamily(entry.Id, entry.Name);
            foreach (var job in entry.Jobs)
            {
                if (string.IsNullOrWhiteSpace(job) || !result.TryAdd($"RPGPlayerClassDefinition:{job}", family))
                    throw new InvalidDataException($"Invalid or duplicate job {job}.");
            }
        }
        return result;
    }
}

public sealed record CharacterCreationRecipe
{
    internal CharacterCreationRecipe(CharacterProgressionProfile profile, string name, string description,
        Func<Guid, IReadOnlyList<ItemRecord>> equipment)
    {
        var family = ClassFamily.Find(profile.ClassId)
            ?? throw new InvalidDataException($"No family for {profile.ClassId}.");
        Option = new(profile.ClassId, name, description, family.Id, family.Name);
        Profile = profile;
        CreateProgression = profile.Create;
        CreateEquipment = equipment;
    }

    public CharacterCreationOption Option { get; }
    public CharacterProgressionProfile Profile { get; }
    public Func<Guid, IReadOnlyList<ItemRecord>> CreateEquipment { get; init; }
    public Func<Guid, CharacterProgressionState> CreateProgression { get; init; }
}

/// <summary>The same immutable selection drives both the advertised options and creation requests.</summary>
public sealed class CharacterCreationMenu
{
    private readonly Dictionary<string, CharacterCreationRecipe> byId;

    internal CharacterCreationMenu(CharacterCreationRecipe[] recipes)
    {
        byId = recipes.ToDictionary(recipe => recipe.Option.ClassId, StringComparer.Ordinal);
        Options = Array.AsReadOnly(recipes.Select(recipe => recipe.Option).ToArray());
    }

    public IReadOnlyList<CharacterCreationOption> Options { get; }

    // Only an omitted class selects the legacy default. Aliases are for restoring existing saves.
    public CharacterCreationRecipe? Resolve(string? classId) =>
        byId.GetValueOrDefault(classId ?? CharacterCreationCatalog.LegacyDefaultClassId);
}

public static class CharacterCreationCatalog
{
    public const string LegacyDefaultClassId = FirstSliceProgression.ClassId;
    private static readonly CharacterCreationRecipe[] StandardRecipes =
    [
        new(GreatSwordProgression.Rules, "대검 전사",
            "대검의 차지 공격과 회전 공격으로 빈틈을 공략하는 근접 전투 직업입니다.",
            FirstSliceStarterEquipment.Create)
    ];
    private static readonly CharacterCreationRecipe[] AllRecipes =
    [
        .. StandardRecipes,
        new(BowArcherProgression.Rules, "궁수",
            "후퇴 사격으로 거리를 벌리고 집중 조준과 연속 사격으로 적을 압박하는 원거리 직업입니다.",
            FirstSliceStarterEquipment.CreateBowArcher)
    ];
    public static CharacterCreationMenu Standard { get; } = new(StandardRecipes);
    public static CharacterCreationMenu LocalDevelopment { get; } = new(AllRecipes);
    internal static IEnumerable<CharacterProgressionProfile> Profiles => AllRecipes.Select(recipe => recipe.Profile);

    public static CharacterCreationRecipe Default { get; } = Standard.Resolve(null)
        ?? throw new InvalidDataException("Missing default character creation recipe.");
    public static IReadOnlyList<CharacterCreationOption> Options => Standard.Options;
    public static CharacterCreationRecipe? Resolve(string? classId) => Standard.Resolve(classId);
    public static bool IsSupported(string? classId) => Resolve(classId) is not null;
}
