#if WITH_DEV_AUTOMATION_TESTS

#include "Component/Skill/RPGPlayerSkillComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Input/Events.h"
#include "Misc/ScopeExit.h"
#include "PlayerClass/RPGPlayerClassDefinition.h"
#include "RPGAbilityTags.h"
#include "Skill/RPGSkillCatalogSubsystem.h"
#include "Skill/RPGSkillDefinition.h"
#include "UI/MVVM/RPGSkillViewModel.h"
#include "UI/ViewModel/RPGSkillSlotViewModel.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"
#include "Misc/AutomationTest.h"
#include "UI/Skill/RPGSkillWindow.h"
#include "Widgets/SWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSkillWindowCloseInputTest,
	"ProjectRPG.Skill.UI.CloseInput", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSkillWindowCloseInputTest::RunTest(const FString& Parameters)
{
	UClass* Class = LoadClass<URPGSkillWindow>(nullptr,
		TEXT("/Game/Blueprints/UI/Skill/WBP_SkillWindow.WBP_SkillWindow_C"));
	if (!TestNotNull(TEXT("Authored skill window"), Class)) return false;
	URPGSkillWindow* Window = NewObject<URPGSkillWindow>(GetTransientPackage(), Class);
	if (!TestTrue(TEXT("Authored widget initializes"), Window->Initialize())) return false;
	Window->SetCloseKeys({EKeys::K});
	const TSharedRef<SWidget> SlateWindow = Window->TakeWidget();
	int32 CloseCount = 0;
	const FDelegateHandle Closed = Window->OnWindowClosed.AddLambda([&CloseCount]() { ++CloseCount; });
	const auto Press = [&SlateWindow](const FKey Key, bool bRepeat = false)
	{
		return SlateWindow->OnPreviewKeyDown(FGeometry(),
			FKeyEvent(Key, FModifierKeysState(), 0, bRepeat, 0, 0));
	};

	Window->ActivateWidget();
	TestTrue(TEXT("Holding the opening key consumes repeats"), Press(EKeys::K, true).IsEventHandled());
	TestTrue(TEXT("Holding the opening key keeps the window open"), Window->IsActivated());
	TestEqual(TEXT("Repeated key does not close"), CloseCount, 0);
	TestTrue(TEXT("A fresh toggle press closes"), Press(EKeys::K).IsEventHandled());
	TestFalse(TEXT("Toggle deactivates the window"), Window->IsActivated());
	TestEqual(TEXT("Close notification is delivered once"), CloseCount, 1);

	Window->SetCloseKeys({EKeys::J});
	Window->ActivateWidget();
	Press(EKeys::K);
	TestTrue(TEXT("Previous key no longer closes after rebinding"), Window->IsActivated());
	TestTrue(TEXT("Remapped key closes"), Press(EKeys::J).IsEventHandled());
	TestFalse(TEXT("Remapped key deactivates"), Window->IsActivated());
	Window->ActivateWidget();
	TestTrue(TEXT("Escape closes independently of the binding"), Press(EKeys::Escape).IsEventHandled());
	TestFalse(TEXT("Escape deactivates"), Window->IsActivated());
	Window->OnWindowClosed.Remove(Closed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRPGSkillWindowRestoreTest,
	"ProjectRPG.Skill.UI.RestoreAndRepossess", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRPGSkillWindowRestoreTest::RunTest(const FString&)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	Instance->InitializeForMinimalNetRPC(FName(*FString::Printf(TEXT("/Temp/SkillWindow_%s"),
		*FGuid::NewGuid().ToString(EGuidFormats::Digits))));
	auto* World = Instance->GetWorld();
	if (!TestNotNull(TEXT("Skill window world"), World)) return false;
#if UE_SUPPORT_FOR_ACTOR_TICK_DISABLE
	World->EnableActorTickAndUserCallbacks(true);
#endif
	World->InitializeActorsForPlay(FURL());
	auto* Viewport = NewObject<UGameViewportClient>(GEngine);
	Instance->GetWorldContext()->GameViewport = Viewport;
	Viewport->Init(*Instance->GetWorldContext(), Instance.Get(), false);
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		Viewport->DetachViewportClient();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	FString Error;
	auto* LocalPlayer = Instance->CreateLocalPlayer(0, Error, false);
	auto* Controller = World->SpawnActor<APlayerController>();
	if (!LocalPlayer || !Controller) return false;
	World->AddController(Controller);
	Controller->SetPlayer(LocalPlayer);
	auto* First = World->SpawnActor<APawn>();
	auto* Second = World->SpawnActor<APawn>();
	auto* Growth = NewObject<URPGPlayerSkillComponent>(First);
	Growth->RegisterComponent();
	Controller->Possess(First);
	auto* WidgetClass = LoadClass<URPGSkillWindow>(nullptr,
		TEXT("/Game/Blueprints/UI/Skill/WBP_SkillWindow.WBP_SkillWindow_C"));
	if (!TestNotNull(TEXT("Authored widget"), WidgetClass)) return false;
	auto* Window = CreateWidget<URPGSkillWindow>(Controller, WidgetClass);
	if (!TestNotNull(TEXT("Local skill window"), Window)) return false;
	const auto Slate = Window->TakeWidget();
	const auto* ModelField = FindFProperty<FObjectPropertyBase>(Window->GetClass(), TEXT("SkillViewModel"));
	if (!TestNotNull(TEXT("Model field"), ModelField)) return false;
	auto* Model = Cast<URPGSkillViewModel>(ModelField->GetObjectPropertyValue_InContainer(Window));
	if (!TestNotNull(TEXT("Bound model"), Model)) return false;
	TestTrue(TEXT("Window opens before restore"), Model->SkillSlots.IsEmpty());

	auto* Definition = NewObject<URPGPlayerClassDefinition>(First);
	Definition->ClassId = TEXT("ViewRestore");
	auto* Skill = NewObject<URPGSkillDefinition>(Definition);
	Skill->SkillTag = RPGGameplayTags::Player_Ability_Skill_Charge;
	Definition->Skills.AddDefaulted_GetRef().Definition = Skill;
	const auto* AccessField = FindFProperty<FStructProperty>(Growth->GetClass(), TEXT("SkillAccessState"));
	if (!TestNotNull(TEXT("Skill access field"), AccessField)) return false;
	auto& Access = *AccessField->ContainerPtrToValuePtr<FRPGPlayerSkillAccessState>(Growth);
	Access.ExpectedClassId = Definition->GetPrimaryAssetId();
	Access.ClassDefinition = Definition;
	Access.LoadState = ERPGPlayerSkillLoadState::Ready;
	auto* Notify = Growth->FindFunctionChecked(TEXT("OnRep_ReplicatedSkillData"));
	Growth->ProcessEvent(Notify, nullptr);
	if (!TestEqual(TEXT("Restore populates open window"), Model->SkillSlots.Num(), 1)) return false;
	auto* Original = Model->SkillSlots[0];
	Growth->ProcessEvent(Notify, nullptr);
	TestTrue(TEXT("Repeated delivery keeps one row"), Model->SkillSlots.Num() == 1 && Model->SkillSlots[0] == Original);
	Controller->Possess(Second);
	TestNull(TEXT("Previous slot cannot command old pawn"), Original->GetOwnerComponent());
	Growth->ProcessEvent(Notify, nullptr);
	TestTrue(TEXT("Old pawn update ignored"), Model->SkillSlots.IsEmpty());
	Controller->Possess(First);
	TestEqual(TEXT("Already restored pawn rebinds"), Model->SkillSlots.Num(), 1);
	Access.LoadState = ERPGPlayerSkillLoadState::Failed;
	Growth->ProcessEvent(Notify, nullptr);
	TestTrue(TEXT("Invalidation clears list"), Model->SkillSlots.IsEmpty());
	auto* Catalog = Instance->GetSubsystem<URPGSkillCatalogSubsystem>();
	TestTrue(TEXT("No global skill discovery"), Catalog && !Catalog->HasRequestedDefinitions());
	return true;
}

#endif
