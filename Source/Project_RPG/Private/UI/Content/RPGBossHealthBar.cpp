#include "UI/Content/RPGBossHealthBar.h"

#include "AI/RPGBossAIComponent.h"
#include "AbilitySystemComponent.h"
#include "Attribute/RPGAttributeSet.h"
#include "Blueprint/WidgetTree.h"
#include "Character/RPGBossCharacter.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "FunctionLibrary/RPGCoreFunctionLibrary.h"
#include "GameState/RPGBossBattleGameState.h"
#include "Engine/World.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "RPGBossHealthBar"

FRPGBossHealthBars FRPGBossHealthBars::Calculate(float Health, float Maximum, int32 Count)
{
	if (!FMath::IsFinite(Health) || !FMath::IsFinite(Maximum) || Maximum <= 0.f || Health <= 0.f || Count < 1 || Count > 999)
	{
		return {};
	}

	// Use exactly the server's float division and <= comparison at a bar boundary.
	// Rounding up the scaled fraction alone can turn a boundary into a sliver of the next bar.
	const float Fraction = FMath::Min(Health, Maximum) / Maximum;
	const double Scaled = static_cast<double>(Fraction) * Count;
	const int32 Lower = FMath::FloorToInt(Scaled);
	const int32 Remaining = Lower > 0 && Fraction <= static_cast<float>(Lower) / Count ? Lower : Lower + 1;
	const float Fill = Fraction == static_cast<float>(Remaining) / Count ? 1.f
		: FMath::Clamp(static_cast<float>(Scaled - (Remaining - 1)), 0.f, 1.f);
	return {Remaining, Fill, Fraction};
}

TSharedRef<SWidget> URPGBossHealthBar::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Bounds = WidgetTree->ConstructWidget<USizeBox>();
		Bounds->SetWidthOverride(990.f);
		Bounds->SetHeightOverride(96.f);
		WidgetTree->RootWidget = Bounds;
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	return Super::RebuildWidget();
}

void URPGBossHealthBar::ClearBars()
{
	Bars = {};
	Encounter = Revision = INDEX_NONE;
	ClockSeconds = INDEX_NONE;
	LastHealth = -1.f;
	HitAge = LossAge = 1.f;
}

void URPGBossHealthBar::SetBoss(ARPGBossCharacter* InBoss)
{
	if (Boss.Get() == InBoss && (InBoss || Encounter == INDEX_NONE)) return;
	if (auto* Previous = Boss.Get())
	{
		if (auto* ASC = Previous->GetAbilitySystemComponent())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetCurrentHealthAttribute()).RemoveAll(this);
			ASC->GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetMaxHealthAttribute()).RemoveAll(this);
		}
		if (IsValid(Previous->BossAIComponent))
		{
			Previous->BossAIComponent->OnBossStateChanged.RemoveDynamic(this, &ThisClass::OnEncounterChanged);
		}
	}
	Boss = InBoss;
	ClearBars();
	if (IsValid(InBoss))
	{
		if (auto* ASC = InBoss->GetAbilitySystemComponent())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetCurrentHealthAttribute()).AddUObject(this, &ThisClass::OnHealthChanged);
			ASC->GetGameplayAttributeValueChangeDelegate(URPGAttributeSet::GetMaxHealthAttribute()).AddUObject(this, &ThisClass::OnHealthChanged);
		}
		if (IsValid(InBoss->BossAIComponent))
		{
			InBoss->BossAIComponent->OnBossStateChanged.AddUniqueDynamic(this, &ThisClass::OnEncounterChanged);
		}
	}
	Refresh();
}

void URPGBossHealthBar::NativeDestruct()
{
	SetBoss(nullptr);
	Super::NativeDestruct();
}

void URPGBossHealthBar::OnHealthChanged(const FOnAttributeChangeData& Change)
{
	Refresh();
}

void URPGBossHealthBar::OnEncounterChanged(const FRPGBossState& Previous, const FRPGBossState& Current)
{
	Refresh();
}

void URPGBossHealthBar::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (Encounter == INDEX_NONE) return;
	const auto* Battle = GetWorld() ? GetWorld()->GetGameState<ARPGBossBattleGameState>() : nullptr;
	const int32 Seconds = Battle && Battle->GetBattleSnapshot().Boss == Boss.Get()
		? FMath::FloorToInt(Battle->GetRemainingBattleTime()) : INDEX_NONE;
	const bool bRepaint = Seconds != ClockSeconds || HitAge < .4f || LossAge < .95f;
	ClockSeconds = Seconds;
	HitAge = FMath::Min(HitAge + DeltaTime, 1.f);
	LossAge = FMath::Min(LossAge + DeltaTime, 1.f);
	if (bRepaint)
	{
		if (const auto Widget = GetCachedWidget()) Widget->Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void URPGBossHealthBar::Refresh()
{
	if (const auto Widget = GetCachedWidget()) Widget->Invalidate(EInvalidateWidgetReason::Paint);
	const auto* Target = Boss.Get();
	const auto* ASC = Target ? Target->GetAbilitySystemComponent() : nullptr;
	if (!IsValid(ASC) || Target->IsActorBeingDestroyed() || !IsValid(Target->BossAIComponent))
	{
		ClearBars();
		return;
	}
	const auto State = Target->BossAIComponent->GetBossState();
	const float Maximum = ASC->GetNumericAttribute(URPGAttributeSet::GetMaxHealthAttribute());
	const float Current = ASC->GetNumericAttribute(URPGAttributeSet::GetCurrentHealthAttribute());
	if (State.EncounterState != ERPGBossEncounterState::InCombat || State.HealthBarCount < 1 ||
		!FMath::IsFinite(Maximum) || Maximum <= 0.f || !FMath::IsFinite(Current))
	{
		ClearBars();
		return;
	}

	const float Health = FMath::Clamp(Current, 0.f, Maximum);
	const bool bNew = Encounter != State.EncounterId;
	if (bNew || Revision != State.Revision)
	{
		FText DisplayName = State.BossDisplayName;
		if (DisplayName.IsEmpty())
		{
			// The local HP ability supplies the existing authored name on older bosses.
			const auto* Host = GetTypedOuter<UUserWidget>();
			const auto* Name = Host ? Cast<UTextBlock>(Host->GetWidgetFromName(TEXT("BossNameText"))) : nullptr;
			if (Name) DisplayName = Name->GetText();
		}
		Title = FText::Format(LOCTEXT("Phase", "{0}   ·   {1}페이즈"),
			DisplayName.IsEmpty() ? LOCTEXT("Boss", "보스") : DisplayName, FText::AsNumber(State.PhaseIndex + 1));
		NextPhase = State.NextPhaseHealthFraction;
		Revision = State.Revision;
	}
	if (!bNew && Health == LastHealth && Maximum == LastMaximum) return;

	const auto Next = FRPGBossHealthBars::Calculate(Health, Maximum, State.HealthBarCount);
	if (!bNew && Maximum == LastMaximum && Health < LastHealth)
	{
		const int32 Lost = Bars.Remaining - Next.Remaining;
		TrailStart = Lost > 0 ? 1.f : Bars.Fill;
		HitAge = 0.f;
		if (Lost > 0)
		{
			LossText = FString::Printf(TEXT("−%d줄"), Lost);
			LossAge = 0.f;
		}
	}
	else
	{
		HitAge = LossAge = 1.f;
	}
	Encounter = State.EncounterId;
	LastHealth = Health;
	LastMaximum = Maximum;
	Bars = Next;
	CountText = FString::Printf(TEXT("×%d"), Bars.Remaining);
	FNumberFormattingOptions Format;
	Format.SetMaximumFractionalDigits(2);
	auto Number = [&Format](float Value)
	{
		return Value > 0.f && Value < .01f ? LOCTEXT("TinyHP", "<0.01") : FText::AsNumber(Value, &Format);
	};
	HealthText = FText::Format(LOCTEXT("Amount", "{0} / {1}"), Number(Health), Number(Maximum));
}

int32 URPGBossHealthBar::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull,
	FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, G, Cull, Out, Layer, Style, bEnabled);
	if (Encounter == INDEX_NONE || !Boss.IsValid() || G.GetLocalSize().X < 200.f) return Layer;

	const auto* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FLinearColor Tint = Style.GetColorAndOpacityTint();
	const FLinearColor Gold(1.f, .74f, .36f);
	const FLinearColor Ink(.009f, .006f, .012f, .96f);
	auto Rect = [&G](float X, float Y, float W, float H)
	{
		return G.ToPaintGeometry(FVector2f(W,H), FSlateLayoutTransform(FVector2f(X,Y)));
	};
	auto Box = [&](int32 Z, float X, float Y, float W, float H, FLinearColor Color)
	{
		if (W > 0.f) FSlateDrawElement::MakeBox(Out, Layer+Z, Rect(X,Y,W,H), White, ESlateDrawEffect::None, Color*Tint);
	};
	auto Line = [&](int32 Z, TArray<FVector2D> Points, float Thickness, FLinearColor Color)
	{
		FSlateDrawElement::MakeLines(Out, Layer+Z, G.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color*Tint, true, Thickness);
	};
	auto Label = [&](float X, float Y, const FString& Value, int32 Size, FLinearColor Color)
	{
		const auto Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
		const FVector2D Extent = Measure->Measure(Value, Font);
		X -= Extent.X * .5f;
		Y -= Extent.Y * .5f;
		FSlateDrawElement::MakeText(Out, Layer+9, Rect(X+1,Y+1,Extent.X,Extent.Y), Value, Font, ESlateDrawEffect::None,
			FLinearColor(Ink.R, Ink.G, Ink.B, Color.A)*Tint);
		FSlateDrawElement::MakeText(Out, Layer+10, Rect(X,Y,Extent.X,Extent.Y), Value, Font, ESlateDrawEffect::None, Color*Tint);
	};

	const float Width = G.GetLocalSize().X;
	const float Left = 34.f;
	const float Span = Width - Left - 116.f;
	const float NumberX = Width - 57.f;
	const float Edge = Span * Bars.Fill;
	const FLinearColor Hues[] = {FLinearColor(.77f,.035f,.065f), FLinearColor(.44f,.06f,.53f), FLinearColor(.72f,.05f,.23f)};
	const auto Hue = Bars.Remaining == 1 ? FLinearColor(1.f,.025f,.025f) : Hues[(Bars.Remaining+2)%3];
	const auto Reserve = Bars.Remaining > 1 ? Hues[(Bars.Remaining+1)%3] * FLinearColor(.23f,.22f,.32f) : Ink;

	// A dark backplate keeps the title legible over bright telegraphs.
	const float Center = Width * .5f;
	FSlateDrawElement::MakeGradient(Out, Layer+1, Rect(0,0,Width,30), {
		FSlateGradientStop(FVector2f(0,0), FLinearColor::Transparent),
		FSlateGradientStop(FVector2f(Width*.36f,0), Ink*Tint),
		FSlateGradientStop(FVector2f(Width*.64f,0), Ink*Tint),
		FSlateGradientStop(FVector2f(Width,0), FLinearColor::Transparent)}, Orient_Vertical);
	Label(Center, 15.f, Title.ToString(), 16, Gold);
	if (ClockSeconds != INDEX_NONE)
	{
		Box(2, Width-102.f, 2, 90, 26, Ink);
		Label(NumberX, 15.f, URPGCoreFunctionLibrary::FormatTimeToMMSS(ClockSeconds), 14, Gold);
	}
	Box(1, Left-3, 29, Width-Left+3, 36, Gold);
	Box(2, Left-2, 30, Width-Left+1, 34, Ink);
	Box(3, Left, 32, Span, 30, Reserve);
	if (HitAge < .4f)
	{
		const float Fade = FMath::Clamp((.4f-HitAge)/.32f, 0.f, 1.f);
		Box(4, Left+Edge, 32, (Span*TrailStart-Edge)*Fade, 30, FLinearColor(1,.85f,.63f,Fade));
	}
	if (Edge > 0.f)
	{
		FSlateDrawElement::MakeGradient(Out, Layer+5, Rect(Left,32,Edge,30), {
			FSlateGradientStop(FVector2f(0,0), (Hue+FLinearColor(.2f,.14f,.09f,0))*Tint),
			FSlateGradientStop(FVector2f(0,6), Hue*Tint),
			FSlateGradientStop(FVector2f(0,16), Hue*Tint),
			FSlateGradientStop(FVector2f(0,17), Hue*FLinearColor(.68f,.58f,.66f)*Tint),
			FSlateGradientStop(FVector2f(0,30), Hue*FLinearColor(.45f,.54f,.6f)*Tint)}, Orient_Horizontal);
		Box(6, Left+Edge-2, 32, 2, 30, Gold);
	}
	if (LossAge < .25f) Box(7, Left, 32, Span, 30, FLinearColor(1,.87f,.65f,.42f*(1.f-LossAge/.25f)));
	Box(7, Left+Span+1, 30, 2, 34, Gold);
	if (Bars.Remaining == 1) Box(3, Left+Span+3, 30, 112, 34, FLinearColor(.15f,.004f,.012f));
	Label(Left+Span*.5f, 47, HealthText.ToString(), 15, FLinearColor::White);
	Label(NumberX, 46, CountText, LossAge < .13f ? 24 : 21, Gold);
	if (LossAge < .95f)
	{
		const float Fade = FMath::Min(1.f, (.95f-LossAge)*3.f);
		Label(NumberX, 77+LossAge*6, LossText, 15, FLinearColor(1,.75f,.4f,Fade));
	}

	// Overall progress and the next automatic transition, independent of the current bar.
	Box(1, Left, 66, Span, 5, Ink);
	Box(2, Left, 67, Span*Bars.Total, 3, Gold);
	if (NextPhase > 0.f && NextPhase < 1.f)
	{
		const float X = Left+Span*NextPhase;
		Line(3, {{X-4,68},{X,64},{X+4,68},{X,72},{X-4,68}}, 3, Ink);
		Line(4, {{X-3,68},{X,65},{X+3,68},{X,71},{X-3,68}}, 2, FLinearColor::White);
	}
	// Faceted crest at the start of the health rail.
	Line(6, {{5,26},{20,35},{31,19},{42,35},{57,26},{46,51},{31,73},{16,51},{5,26}}, 3, Gold);
	Line(7, {{31,34},{31,56}}, 21, Ink);
	Line(8, {{31,25},{44,46},{31,67},{18,46},{31,25}}, 3, Gold);
	Line(8, {{31,34},{37,46},{31,58},{25,46},{31,34}}, 6, FLinearColor(.9f,.035f,.08f));
	Line(9, {{31,37},{31,54}}, 2, Gold);
	Line(9, {{25,45},{37,45}}, 2, Gold);
	return Layer+10;
}

#undef LOCTEXT_NAMESPACE
