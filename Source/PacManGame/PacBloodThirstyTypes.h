#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "PacBloodThirstyTypes.generated.h"
// clang-format on

// How often the ability can be earned.
UENUM(BlueprintType)
enum class EPacBloodThirstyRule : uint8
{
    Disabled,
    OncePerLevel,
    OncePerLife,
    Repeating
};

UENUM(BlueprintType)
enum class EPacBloodThirstyPhase : uint8
{
    None,
    Dash,         // fast, still killable
    Bloodthirsty  // unkillable, destroys every ghost it touches
};

// One level's rules. Lives in the maze data asset.
USTRUCT(BlueprintType)
struct FPacBloodThirstySettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BloodThirsty")
    EPacBloodThirstyRule Rule = EPacBloodThirstyRule::Repeating;

    // Pellets to eat for each ability: the first entry for the first one, the
    // second for the next, and so on. The last entry repeats. OncePerLevel and
    // OncePerLife only use the first entry.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BloodThirsty")
    TArray<int32> PelletsPerAbility = {15, 115};

    // Unused abilities that can be held. While full, pellets do not count.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "BloodThirsty",
              meta     = (ClampMin = "1"))
    int32 MaxHeld = 1;

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "BloodThirsty",
              meta     = (ClampMin = "0"))
    int32 DashTiles = 4;

    // Times the base speed.
    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "BloodThirsty",
              meta     = (ClampMin = "0.1"))
    float DashSpeedMultiplier = 10.0f;

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "BloodThirsty",
              meta     = (ClampMin = "0"))
    int32 BloodthirstyTiles = 2;

    UPROPERTY(EditAnywhere,
              BlueprintReadWrite,
              Category = "BloodThirsty",
              meta     = (ClampMin = "0.1"))
    float BloodthirstySpeedMultiplier = 2.0f;

    // Hitting a wall before the last tile: true uses the ability up, false
    // gives it back.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BloodThirsty")
    bool bLoseAbilityOnWallHit = false;
};
