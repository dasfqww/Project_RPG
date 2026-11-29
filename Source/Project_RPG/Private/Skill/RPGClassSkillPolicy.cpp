#include "Skill/RPGClassSkillPolicy.h"

#include "Ability/RPGGameplayAbility.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"

IRPGClassSkillPolicy* IRPGClassSkillPolicy::FindFor(const AActor* Avatar)
{
	const auto* Growth = IsValid(Avatar) ? Avatar->FindComponentByClass<URPGPlayerSkillComponent>() : nullptr;
	const auto* Class = Growth ? Growth->GetPlayerClassDefinition() : nullptr;
	return Cast<IRPGClassSkillPolicy>(Class ? Class->IdentityAbility.GetDefaultObject() : nullptr);
}

void IRPGClassSkillPolicy::NotifyCombatContextChanged(AActor* Avatar, ERPGClassCombatChange Change)
{
	if (!IsValid(Avatar) || !Avatar->HasAuthority()) return;
	auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Avatar);
	if (!ASC || ASC->GetAvatarActor() != Avatar) return;

	// Revoking dungeon authority hides the class definition before cleanup runs.
	FScopedAbilityListLock Lock(*ASC);
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (!Cast<IRPGClassSkillPolicy>(Spec.Ability.Get())) continue;
		for (UGameplayAbility* Instance : Spec.GetAbilityInstances())
		{
			if (auto* Policy = Cast<IRPGClassSkillPolicy>(Instance))
			{
				Policy->OnCombatContextChanged(*Avatar, *ASC, Change);
			}
		}
	}
}
