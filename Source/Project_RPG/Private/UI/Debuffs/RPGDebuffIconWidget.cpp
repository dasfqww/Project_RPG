#include "UI/Debuffs/RPGDebuffIconWidget.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/SLeafWidget.h"

class SRPGDebuffIcon : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SRPGDebuffIcon) {} SLATE_END_ARGS()
	void Construct(const FArguments&) {}
	void SetAtlas(UTexture2D* Texture)
	{
		AtlasBrush.SetResourceObject(Texture);
		AtlasBrush.DrawAs = ESlateBrushDrawType::Image;
		AtlasBrush.ImageType = ESlateBrushImageType::FullColor;
	}
	void SetKind(ERPGHUDDebuffKind Value)
	{
		Kind = Value;
		// The authored 1448x1086 sheet has four equal columns and measured row seams.
		// Inset by two texels to keep linear sampling away from adjacent artwork.
		const int32 Index = FMath::Clamp(int32(Value), 0, int32(ERPGHUDDebuffKind::Count)-1);
		constexpr float Rows[] = {0.f, 360.f, 698.f, 1086.f};
		const int32 Col = Index % 4, Row = Index / 4;
		AtlasBrush.SetUVRegion(FBox2f(FVector2f((362.f*Col+2.f)/1448.f, (Rows[Row]+2.f)/1086.f),
			FVector2f((362.f*(Col+1)-2.f)/1448.f, (Rows[Row+1]-2.f)/1086.f)));
		Invalidate(EInvalidateWidgetReason::Paint);
	}
	void SetTiming(float Fraction, bool bExpiring, double ArrivalTime)
	{
		RemainingFraction = Fraction; bNearExpiry = bExpiring; LastArrivalTime = ArrivalTime;
		Invalidate(EInvalidateWidgetReason::Paint);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(36,36); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& List,
		int32 Layer, const FWidgetStyle& Style, bool) const override
	{
		const FVector2D Size = G.GetLocalSize();
		const FVector2D AbsoluteSize = G.GetAbsoluteSize();
		// A screen-space WidgetComponent can paint its newly populated ScaleBox before
		// the next layout pass. Do not submit an empty line batch to Slate in that frame.
		if (!FMath::IsFinite(Size.X) || !FMath::IsFinite(Size.Y)
			|| !FMath::IsFinite(AbsoluteSize.X) || !FMath::IsFinite(AbsoluteSize.Y)
			|| Size.X <= UE_SMALL_NUMBER || Size.Y <= UE_SMALL_NUMBER
			|| AbsoluteSize.X < 1. || AbsoluteSize.Y < 1.)
		{
			return Layer;
		}
		const FLinearColor Tint = Style.GetColorAndOpacityTint();
		const FLinearColor Accent = RPGDebuffPresentation::Color(Kind);
		const FLinearColor Color = Accent * Tint;
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
		auto Box = [&](int32 AtLayer, float X, float Y, float W, float H, FLinearColor Ink, const FSlateBrush* Brush)
		{
			if (W <= 0.f || H <= 0.f) return;
			FSlateDrawElement::MakeBox(List, AtLayer, G.ToPaintGeometry(FVector2f(Size.X*W,Size.Y*H),
				FSlateLayoutTransform(FVector2f(Size.X*X,Size.Y*Y))), Brush, ESlateDrawEffect::None, Ink * Tint);
		};
		const double Now = FPlatformTime::Seconds();
		const float Arrival = LastArrivalTime >= 0. ? float(FMath::Clamp(1. - (Now-LastArrivalTime)/.85,0.,1.)) : 0.f;
		// Low-frequency warning pulse, preserving the artwork and timer contrast.
		const float Warning = bNearExpiry ? .68f + .32f * FMath::Sin(float(Now - FMath::FloorToDouble(Now)) * 2.f * UE_PI) : 0.f;
		FLinearColor Frame = FLinearColor::LerpUsingHSV(FLinearColor(.25f,.16f,.16f), Accent, .45f);
		if (bNearExpiry) Frame = FMath::Lerp(FLinearColor(.72f,.24f,.035f), FLinearColor(1.f,.76f,.22f), Warning);
		if (Arrival > 0.f) Frame = FMath::Lerp(Frame, FLinearColor(1.f,.93f,.68f), Arrival);
		Box(Layer, 0,0,1,1, FLinearColor(.009f,.008f,.012f,.98f), White);
		Box(Layer, .035f,.035f,.93f,.93f, Frame, White);
		Box(Layer+1, .075f,.075f,.85f,.85f, FLinearColor(.025f,.035f,.055f,.98f), White);
		if (AtlasBrush.GetResourceObject())
		{
			Box(Layer+2, .075f,.075f,.85f,.85f, FLinearColor::White, &AtlasBrush);
		}
		auto Line = [&](std::initializer_list<FVector2D> Points, FLinearColor Ink, float Width = 2.f)
		{
			TArray<FVector2D> Scaled;
			for (const auto& P : Points)
			{
				const FVector2D Local(P.X * Size.X, P.Y * Size.Y);
				// In particular, the countdown strip can shrink below a pixel just
				// before expiration. Avoid coincident/subpixel line endpoints.
				if (Scaled.IsEmpty() || FVector2D::DistSquared(G.LocalToAbsolute(Scaled.Last()), G.LocalToAbsolute(Local)) >= .25 * .25)
					Scaled.Add(Local);
			}
			if (Scaled.Num() >= 2)
				FSlateDrawElement::MakeLines(List, Layer + 1, G.ToPaintGeometry(), Scaled, ESlateDrawEffect::None, Ink, true, Width);
		};
		// Keep the original silhouette fallback for missing/unavailable artwork.
		if (!AtlasBrush.GetResourceObject()) switch (Kind)
		{
		case ERPGHUDDebuffKind::Poison:
			Line({{.32,.19},{.68,.19},{.68,.35},{.83,.67},{.73,.81},{.27,.81},{.17,.67},{.32,.35},{.32,.19}},Color);
			Line({{.32,.52},{.68,.52},{.57,.7},{.43,.7},{.32,.52}},Color); break;
		case ERPGHUDDebuffKind::Bleed:
			Line({{.50,.14},{.76,.56},{.76,.70},{.62,.84},{.38,.84},{.24,.70},{.24,.56},{.50,.14}},Color);
			Line({{.38,.64},{.44,.74},{.55,.76}},Color); break;
		case ERPGHUDDebuffKind::Silence:
			Line({{.5,.15},{.79,.31},{.79,.69},{.5,.85},{.21,.69},{.21,.31},{.5,.15}},Color);
			Line({{.28,.72},{.72,.28}},Color,3.f); break;
		case ERPGHUDDebuffKind::Root:
			Line({{.18,.35},{.18,.57},{.34,.68},{.53,.57},{.53,.35},{.34,.24},{.18,.35}},Color);
			Line({{.47,.43},{.47,.65},{.66,.76},{.82,.65},{.82,.43},{.66,.32},{.47,.43}},Color); break;
		case ERPGHUDDebuffKind::Slow:
			Line({{.5,.18},{.5,.82}},Color); Line({{.22,.33},{.78,.67}},Color); Line({{.22,.67},{.78,.33}},Color);
			Line({{.38,.27},{.5,.38},{.62,.27}},Color); Line({{.38,.73},{.5,.62},{.62,.73}},Color); break;
		case ERPGHUDDebuffKind::Burn:
			Line({{.52,.13},{.68,.4},{.72,.28},{.84,.6},{.75,.79},{.5,.87},{.27,.77},{.2,.56},{.41,.28},{.4,.55},{.52,.13}},Color);
			Line({{.5,.48},{.62,.68},{.5,.8},{.39,.68},{.5,.48}},Color); break;
		case ERPGHUDDebuffKind::DefenseReduction:
			Line({{.5,.17},{.8,.28},{.75,.63},{.5,.84},{.25,.63},{.2,.28},{.5,.17}},Color);
			Line({{.58,.23},{.43,.44},{.61,.51},{.44,.77}},Color); break;
		case ERPGHUDDebuffKind::DamageTakenIncrease:
			Line({{.73,.18},{.8,.25},{.47,.65},{.35,.57},{.73,.18}},Color);
			Line({{.28,.52},{.57,.76}},Color); Line({{.42,.64},{.26,.82}},Color);
			Line({{.2,.25},{.2,.43}},Color); Line({{.11,.34},{.29,.34}},Color); break;
		case ERPGHUDDebuffKind::Stun:
			Line({{.6,.15},{.3,.54},{.51,.54},{.4,.86},{.75,.43},{.53,.43},{.6,.15}},Color); break;
		case ERPGHUDDebuffKind::Knockback:
			Line({{.18,.36},{.5,.36},{.5,.22},{.82,.5},{.5,.78},{.5,.64},{.18,.64}},Color); break;
		case ERPGHUDDebuffKind::Knockdown:
			Line({{.24,.48},{.5,.2},{.76,.48}},Color); Line({{.5,.2},{.5,.7}},Color);
			Line({{.22,.83},{.78,.83}},Color); break;
		default:
			Line({{.16,.55},{.34,.55},{.42,.27},{.55,.76},{.65,.45},{.84,.45}},Color); break;
		}
		// Bottom countdown rail stays readable even over bright artwork. New and<br>
		// expiring effects have a stronger edge, without scaling/moving the slot.
		Box(Layer+3, .075f,.86f,.85f,.065f, FLinearColor(.014f,.012f,.019f,.98f), White);
		Box(Layer+4, .075f,.86f,.85f*RemainingFraction,.065f, bNearExpiry ? FLinearColor(1.f,.68f,.16f) : Accent, White);
		if (Arrival > 0.f)
		{
			const FLinearColor Glint(1.f,.94f,.72f,Arrival);
			Box(Layer+4, .035f,.035f,.33f,.05f, Glint, White);
			Box(Layer+4, .035f,.035f,.05f,.33f, Glint, White);
			Box(Layer+4, .635f,.915f,.33f,.05f, Glint, White);
			Box(Layer+4, .915f,.635f,.05f,.33f, Glint, White);
		}
		return Layer + 4;
	}
private:
	ERPGHUDDebuffKind Kind = ERPGHUDDebuffKind::Slow;
	float RemainingFraction = 1.f;
	bool bNearExpiry = false;
	double LastArrivalTime = -1.;
	FSlateBrush AtlasBrush;
};

URPGDebuffIconWidget::URPGDebuffIconWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> Artwork(TEXT("/Game/Assets/Textures/UI/Debuffs/T_DebuffAtlas.T_DebuffAtlas"));
	Atlas = Artwork.Object;
}
void URPGDebuffIconWidget::SetKind(ERPGHUDDebuffKind Value) { Kind = Value; if (Icon) Icon->SetKind(Kind); }
void URPGDebuffIconWidget::SetTiming(float Value, bool bExpiring, bool bNewlyApplied)
{
	Value = FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.f, 1.f) : 0.f;
	if (bNewlyApplied) LastArrivalTime = FPlatformTime::Seconds();
	RemainingFraction = Value;
	bNearExpiry = bExpiring;
	if (Icon) Icon->SetTiming(Value, bNearExpiry, LastArrivalTime);
}
TSharedRef<SWidget> URPGDebuffIconWidget::RebuildWidget()
{
	SAssignNew(Icon, SRPGDebuffIcon);
	Icon->SetAtlas(Atlas); Icon->SetKind(Kind); Icon->SetTiming(RemainingFraction, bNearExpiry, LastArrivalTime);
	return Icon.ToSharedRef();
}
void URPGDebuffIconWidget::ReleaseSlateResources(bool bReleaseChildren) { Super::ReleaseSlateResources(bReleaseChildren); Icon.Reset(); }
