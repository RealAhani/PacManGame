// PacGhostType.h
#pragma once

#include "CoreMinimal.h"
#include "PacGhostType.generated.h"  // must be the LAST include

UENUM(BlueprintType)
enum class EPacGhostType : uint8
{
    Blinky,
    Pinky,
    Inky,
    Clyde
};

UENUM(BlueprintType)
enum class EPacGhostBehaviorMode : uint8
{
    None,
    Scatter,
    Chase,
    Frightened,
    Eaten
};
