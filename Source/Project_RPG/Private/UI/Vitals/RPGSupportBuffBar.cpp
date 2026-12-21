#include "UI/Vitals/RPGSupportBuffBar.h"

#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr float PersonalSize = 34.f;
	constexpr float PartySize = 20.f;
	constexpr float PersonalGap = 5.f;
	constexpr float PartyGap = 2.f;
}

TSharedRef<SWidget> URPGSupportBuffBar::RebuildWidget()
{
	if (!Bounds && WidgetTree)
	{
		Bounds = WidgetTree->ConstructWidget<USizeBox>();
		WidgetTree->RootWidget = Bounds;
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	Update(Displayed, Now);
	return Super::RebuildWidget();
}

void URPGSupportBuffBar::SetParty(const TArray<FRPGSupportBuff>& Effects, double ServerTime)
{
	bParty = true;
	Update(Effects, ServerTime);
}

void URPGSupportBuffBar::BindPersonal(UAbilitySystemComponent* ASC)
{
	bParty = false;
	Source = ASC;
	if (auto* World = GetWorld())
	{
		auto& Timers = World->GetTimerManager();
		Timers.ClearTimer(RefreshTimer);
		// Widget ticks can stop when Slate skips painting. Keep the clock on the same world as GAS.
		if (Source.IsValid()) Timers.SetTimer(RefreshTimer, this, &ThisClass::RefreshPersonal, .1f, true);
	}
	RefreshPersonal();
}

void URPGSupportBuffBar::RefreshPersonal()
{
	const double Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
	auto* ASC = Source.Get();
	Update(RPGSupportBuff::Read(ASC && ASC->GetAvatarActor() == ASC->GetOwner() ? ASC : nullptr, Time), Time);
}

void URPGSupportBuffBar::NativeDestruct()
{
	if (auto* World = GetWorld()) World->GetTimerManager().ClearTimer(RefreshTimer);
	Source.Reset();
	Displayed.Reset();
	Super::NativeDestruct();
}

void URPGSupportBuffBar::Update(const TArray<FRPGSupportBuff>& Effects, double Time)
{
	const bool bHadItems = !Displayed.IsEmpty();
	Now = Time;
	Displayed = Effects.FilterByPredicate([Time](const auto& Item) { return Item.IsActive(Time); });
	if (Bounds)
	{
		const float Width = Displayed.Num() * (bParty ? PartySize + PartyGap : PersonalSize + PersonalGap);
		if (!Bounds->IsWidthOverride() || Bounds->GetWidthOverride() != Width) Bounds->SetWidthOverride(Width);
		const float Height = bParty ? PartySize : PersonalSize + 19.f;
		if (!Bounds->IsHeightOverride() || Bounds->GetHeightOverride() != Height) Bounds->SetHeightOverride(Height);
		if (bHadItems || !Displayed.IsEmpty())
			if (const auto Widget = GetCachedWidget()) Widget->Invalidate(EInvalidateWidgetReason::Paint);
	}
}

int32 URPGSupportBuffBar::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull,
	FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, G, Cull, Out, Layer, Style, bEnabled);
	if (Displayed.IsEmpty() || G.GetAbsoluteSize().X < 1. || G.GetAbsoluteSize().Y < 1.) return Layer;
	const auto* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const float Size = bParty ? PartySize : PersonalSize;
	const auto Tint = Style.GetColorAndOpacityTint();
	const auto Ink = FLinearColor(.008f, .022f, .034f, .97f);
	const auto Font = FCoreStyle::GetDefaultFontStyle("Bold", bParty ? 9 : 11);
	for (int32 Index = 0; Index < Displayed.Num(); ++Index)
	{
		const auto& Item = Displayed[Index];
		const float X = Index * (Size + (bParty ? PartyGap : PersonalGap));
		const float Left = float(Item.EndsAt - Now);
		const float Fraction = FMath::Clamp(Left / RPGSupportBuff::Duration(Item.Kind), 0.f, 1.f);
		const FLinearColor Accent = Item.Kind == ERPGSupportBuff::Haste ? FLinearColor(.21f, 1.f, .68f)
			: Item.Kind == ERPGSupportBuff::Protection ? FLinearColor(.29f, .72f, 1.f) : FLinearColor(1.f, .73f, .24f);
		auto Box = [&](int32 Z, float Dx, float Y, float W, float H, FLinearColor Color)
		{
			FSlateDrawElement::MakeBox(Out, Layer + Z, G.ToPaintGeometry(FVector2f(W, H),
				FSlateLayoutTransform(FVector2f(X + Dx, Y))), White, ESlateDrawEffect::None, Tint * Color);
		};
		auto Text = [&](float Dx, float Y, const FString& Value, FLinearColor Color)
		{
			FSlateDrawElement::MakeText(Out, Layer + 5, G.ToPaintGeometry(FVector2f(Size, 18.f),
				FSlateLayoutTransform(FVector2f(X + Dx, Y))), Value, Font, ESlateDrawEffect::None, Tint * Color);
		};
		auto Line = [&](std::initializer_list<FVector2D> Points)
		{
			TArray<FVector2D> Path;
			for (const auto& P : Points) Path.Emplace(X + Size * P.X, Size * P.Y);
			FSlateDrawElement::MakeLines(Out, Layer + 3, G.ToPaintGeometry(), Path,
				ESlateDrawEffect::None, Accent * Tint, true, bParty ? 1.45f : 2.3f);
		};
		Box(1, 0, 0, Size, Size, Accent * FLinearColor(.44f, .44f, .44f, 1.f));
		Box(2, 1, 1, Size - 2, Size - 2, Ink);
		switch (Item.Kind)
		{
		case ERPGSupportBuff::Haste:
			Line({{.18,.62},{.43,.43},{.25,.21}});
			Line({{.46,.69},{.77,.43},{.53,.16}});
			break;
		case ERPGSupportBuff::Protection:
			Line({{.5,.13},{.79,.23},{.74,.58},{.5,.78},{.26,.58},{.21,.23},{.5,.13}});
			Line({{.5,.18},{.5,.69}});
			break;
		case ERPGSupportBuff::Valor:
			Line({{.2,.72},{.38,.54},{.43,.32},{.72,.18},{.6,.48},{.38,.54}});
			Line({{.21,.4},{.51,.7}});
			break;
		default: break;
		}
		const auto TimerColor = Left <= 1.5f ? FLinearColor(1.f, .53f, .16f) : Accent;
		if (Fraction > 0.f) Box(4, 1, Size - 3, (Size - 2) * Fraction, 2, TimerColor);
		if (Item.Stacks > 1)
		{
			Box(4, Size - 10, 0, 10, 14, Ink);
			Text(Size - 9, 0, FString::FromInt(Item.Stacks), FLinearColor::White);
		}
		if (!bParty)
		{
			Box(4, 0, Size, Size, 18, Ink);
			Text(9, Size, FString::Printf(TEXT("%ds"), FMath::CeilToInt(Left)), TimerColor);
		}
	}
	return Layer + 5;
}
