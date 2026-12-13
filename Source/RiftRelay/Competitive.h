#pragma once

#include "CoreMinimal.h"

// Standalone rules for the future queue service. Never accept identity, elapsed
// time, rating or match results from a player's local save.
namespace Relay::Competitive
{
    struct Rating
    {
        int Points = 1200;
        int Played = 0;
        FString Rank() const;
    };

    struct Ticket
    {
        uint64 Account = 0;
        int Mode = 0;
        int Region = 0;
        int Build = 0;
        int PingMs = 0;
        int WaitSeconds = 0;
        Rating Skill;
    };

    struct Lineup
    {
        TArray<Ticket> Blue, Red;
    };

    // Solo entrants. A ticket can appear at most once in the result.
    TOptional<Lineup> FindMatch(const TArray<Ticket>& Queue);
    enum class Result { Blue, Draw, Red };
    // Update a snapshot only. The caller owns persistence and match deduplication.
    bool ApplyResult(Lineup& Match, Result Outcome);
}
