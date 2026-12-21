#pragma once

#include "Containers/Set.h"
#include "UObject/SoftObjectPath.h"

// Collect the native effects that are not referenced by a montage or Niagara system.
void GatherRPGPilgrimPresentation(FName ClassId, TSet<FSoftObjectPath>& Paths);
