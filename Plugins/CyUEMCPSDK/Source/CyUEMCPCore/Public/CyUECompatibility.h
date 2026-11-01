#pragma once
#include "Runtime/Launch/Resources/Version.h"
#include "Containers/Ticker.h"
#if ENGINE_MAJOR_VERSION == 4
using FCyUETicker = FTicker;
using FCyUETickerHandle = FDelegateHandle;
#else
using FCyUETicker = FTSTicker;
using FCyUETickerHandle = FTSTicker::FDelegateHandle;
#endif

#define CYUE_SDK_VERSION TEXT("0.1.9")
