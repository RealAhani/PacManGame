// clang-format off
#include "PacBloodThirstyComponent.h"
#include "PacGridMovementComponent.h"
#include "PacGhostManager.h"
#include "Logging/PacManLog.h"
// clang-format on

UPacBloodThirstyComponent::UPacBloodThirstyComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UPacBloodThirstyComponent::Initialize(UPacGridMovementComponent* InMovement)
{
    check(InMovement);

    Movement = InMovement;
    Movement->OnDashTile.AddUObject(this, &UPacBloodThirstyComponent::HandleDashTile);
    Movement->OnDashBlocked.AddUObject(this,
                                       &UPacBloodThirstyComponent::HandleDashBlocked);
}

void UPacBloodThirstyComponent::SetGhostManager(APacGhostManager* InGhostManager)
{
    GhostManager = InGhostManager;
}

void UPacBloodThirstyComponent::Configure(FPacBloodThirstySettings const & InSettings)
{
    Settings = InSettings;
}

int32 UPacBloodThirstyComponent::GetPelletsNeeded() const
{
    if (Settings.PelletsPerAbility.IsEmpty())
    {
        return 0;
    }

    int32 const Index = Settings.Rule == EPacBloodThirstyRule::Repeating
                            ? FMath::Min(EarnedThisLevel,
                                         Settings.PelletsPerAbility.Num() - 1)
                            : 0;

    return Settings.PelletsPerAbility[Index];
}

bool UPacBloodThirstyComponent::CanEarn() const
{
    if (Held >= Settings.MaxHeld || Settings.PelletsPerAbility.IsEmpty())
    {
        return false;
    }

    switch (Settings.Rule)
    {
        case EPacBloodThirstyRule::OncePerLevel:
            return EarnedThisLevel == 0;
        case EPacBloodThirstyRule::OncePerLife:
            return EarnedThisLife == 0;
        case EPacBloodThirstyRule::Repeating:
            return true;
        case EPacBloodThirstyRule::Disabled:
        default:
            return false;
    }
}

void UPacBloodThirstyComponent::NotifyPelletEaten()
{
    if (!CanEarn() || ++PelletProgress < GetPelletsNeeded())
    {
        return;
    }

    PelletProgress = 0;
    ++Held;
    ++EarnedThisLevel;
    ++EarnedThisLife;

    UE_LOG(LogPacMan, Log, TEXT("PAC: BloodThirsty ready."));
    OnAbilityReady.Broadcast();
}

bool UPacBloodThirstyComponent::TryActivate()
{
    // Not while paused or dead, and not before Pac-Man faces a direction.
    if (Held <= 0 || IsAbilityRunning() || Movement == nullptr ||
        GhostManager == nullptr || !Movement->IsMovementEnabled() ||
        Movement->GetCurrentDirection() == EPacDirection::None ||
        GetRangeInTiles() <= 0)
    {
        return false;
    }

    --Held;
    Movement->BeginDash();
    StartPhase(Settings.DashTiles > 0 ? EPacBloodThirstyPhase::Dash
                                      : EPacBloodThirstyPhase::Bloodthirsty);

    UE_LOG(LogPacMan, Log, TEXT("PAC: BloodThirsty activated."));
    return true;
}

void UPacBloodThirstyComponent::StartPhase(EPacBloodThirstyPhase const NewPhase)
{
    Phase = NewPhase;

    bool const bBlood = Phase == EPacBloodThirstyPhase::Bloodthirsty;

    PhaseTilesLeft = bBlood ? Settings.BloodthirstyTiles : Settings.DashTiles;
    Movement->SetDashSpeedMultiplier(bBlood ? Settings.BloodthirstySpeedMultiplier
                                            : Settings.DashSpeedMultiplier);
    GhostManager->SetPlayerBloodthirsty(bBlood);
    OnPhaseChanged.Broadcast(Phase);
}

void UPacBloodThirstyComponent::HandleDashTile()
{
    if (!IsAbilityRunning() || --PhaseTilesLeft > 0)
    {
        return;
    }

    if (Phase == EPacBloodThirstyPhase::Dash && Settings.BloodthirstyTiles > 0)
    {
        StartPhase(EPacBloodThirstyPhase::Bloodthirsty);
    }
    else
    {
        EndAbility();
    }
}

void UPacBloodThirstyComponent::HandleDashBlocked()
{
    if (!IsAbilityRunning())
    {
        return;
    }

    if (!Settings.bLoseAbilityOnWallHit)
    {
        ++Held;
    }

    EndAbility();
    Stun();
}

void UPacBloodThirstyComponent::EndAbility()
{
    if (!IsAbilityRunning())
    {
        return;
    }

    Phase = EPacBloodThirstyPhase::None;
    Movement->EndDash();

    if (GhostManager != nullptr)
    {
        GhostManager->SetPlayerBloodthirsty(false);
    }

    OnPhaseChanged.Broadcast(Phase);
}

void UPacBloodThirstyComponent::NotifyPlayerDied()
{
    // Dying in the middle of it loses it; an unused one is kept.
    EndAbility();

    EarnedThisLife = 0;

    if (Settings.Rule == EPacBloodThirstyRule::OncePerLife)
    {
        PelletProgress = 0;
    }
}

void UPacBloodThirstyComponent::Stun()
{
    // TODO: stun state (Pac-Man hit his head). Only the event for now.
    OnStun.Broadcast();
}

void UPacBloodThirstyComponent::SetRangePreviewVisible(bool const bVisible)
{
    // TODO: show / hide the range arrow.
}
