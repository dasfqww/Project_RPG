#pragma once

#include "Templates/SharedPointer.h"

class UUserWidget;
struct FRPGEquipmentLook;

namespace RPGEquipmentStatsPanel
{
	void Attach(UUserWidget& EquipmentWindow, TSharedRef<FRPGEquipmentLook> Look);
}
