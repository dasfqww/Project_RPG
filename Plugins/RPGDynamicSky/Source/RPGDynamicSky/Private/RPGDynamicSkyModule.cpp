#include "Modules/ModuleManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "ShaderCore.h"

class FRPGDynamicSkyModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		const FString ShaderRoot = TEXT("/Plugin/RPGDynamicSky");
		if (!AllShaderSourceDirectoryMappings().Contains(ShaderRoot))
		{
			const FString Directory = IPluginManager::Get().FindPlugin(TEXT("RPGDynamicSky"))->GetBaseDir() / TEXT("Shaders");
			AddShaderSourceDirectoryMapping(ShaderRoot, Directory);
		}
	}
};

IMPLEMENT_MODULE(FRPGDynamicSkyModule, RPGDynamicSky)
