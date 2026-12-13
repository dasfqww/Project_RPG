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

/// <summary>Only creation recipes implemented by the current storage providers are offered.</summary>
public static class CharacterCreationCatalog
{
    public const string LegacyDefaultClassId = FirstSliceProgression.ClassId;
    private static readonly CharacterCreationRecipe[] Recipes =
    [
        new(GreatSwordProgression.Rules, "대검 전사",
            "대검의 차지 공격과 회전 공격으로 빈틈을 공략하는 근접 전투 직업입니다.",
            FirstSliceStarterEquipment.Create)
    ];
    private static readonly Dictionary<string, CharacterCreationRecipe> ById =
        Recipes.ToDictionary(recipe => recipe.Option.ClassId, StringComparer.Ordinal);
    public static CharacterCreationRecipe Default { get; } = ById[LegacyDefaultClassId];
    internal static IEnumerable<CharacterProgressionProfile> Profiles => Recipes.Select(recipe => recipe.Profile);
    public static IReadOnlyList<CharacterCreationOption> Options { get; } =
        Array.AsReadOnly(Recipes.Select(recipe => recipe.Option).ToArray());

    // Only an omitted class selects the legacy default. Aliases are for restoring existing saves.
    public static CharacterCreationRecipe? Resolve(string? classId) =>
        ById.GetValueOrDefault(classId ?? LegacyDefaultClassId);

    public static bool IsSupported(string? classId) => Resolve(classId) is not null;
}
