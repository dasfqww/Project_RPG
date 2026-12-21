#pragma once

#include "CoreMinimal.h"

class APlayerController;
class SWidget;
struct FSlateFontInfo;

namespace RPGRegionParty
{
	TSharedRef<SWidget> MakeMenu(APlayerController* Owner, const FSlateFontInfo& Font);
}
