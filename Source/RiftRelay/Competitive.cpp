#include "Competitive.h"
#include "Relay.h"

namespace Relay::Competitive
{
    namespace
    {
        bool Eligible(const Ticket& T)
        {
            return T.Account && Teams(T.Mode) && T.Build > 0 && T.Region > 0
                && T.PingMs >= 0 && T.PingMs <= 90 && T.WaitSeconds >= 0
                && T.Skill.Played >= 0 && T.Skill.Points >= 0 && T.Skill.Points <= 4000;
        }

        bool Compatible(const Ticket& A, const Ticket& B)
        {
            const int Wait = FMath::Min(120, FMath::Min(A.WaitSeconds, B.WaitSeconds));
            return A.Account != B.Account && A.Mode == B.Mode && A.Region == B.Region && A.Build == B.Build
                && FMath::Abs(A.Skill.Points - B.Skill.Points) <= 150 + 2 * Wait;
        }

        int Total(const TArray<Ticket>& Side)
        {
            int Sum = 0;
            for (const auto& Entry : Side) Sum += Entry.Skill.Points;
            return Sum;
        }
    }

    FString Rating::Rank() const
    {
        if (Played < 5) return TEXT("Калибровка");
        const TCHAR* Tiers[] = { TEXT("Медь"), TEXT("Янтарь"), TEXT("Кварц"), TEXT("Опал"), TEXT("Призма"), TEXT("Зенит") };
        int Index = FMath::Clamp((Points - 600)/300, 0, 5);
        if (Index == 5) return Tiers[Index];
        const int Step = FMath::Clamp(Points-600,0,1499)%300/100;
        return FString::Printf(TEXT("%s %d"), Tiers[Index], 3-Step);
    }

    TOptional<Lineup> FindMatch(const TArray<Ticket>& Queue)
    {
        TArray<Ticket> Sorted;
        for (auto& T : Queue) if (Eligible(T)) Sorted.Add(T);
        Sorted.Sort([](const Ticket& A,const Ticket& B)
        {
            return A.WaitSeconds != B.WaitSeconds ? A.WaitSeconds > B.WaitSeconds : A.Account < B.Account;
        });
        for (int Seed = 0; Seed+5 < Sorted.Num(); ++Seed)
        {
            TArray<Ticket> Pool { Sorted[Seed] };
            for (int i=Seed+1; i<Sorted.Num() && Pool.Num()<6; ++i)
            {
                if (!Pool.ContainsByPredicate([&](const Ticket& T){return !Compatible(T,Sorted[i]);}))
                    Pool.Add(Sorted[i]);
            }
            if (Pool.Num() != 6) continue;
            // Keep the first entrant on blue and compare all ten unique splits.
            int Best = MAX_int32;
            Lineup Chosen;
            for (int I=1; I<=4; ++I)
            {
                for (int J=I+1; J<=5; ++J)
                {
                    Lineup Trial;
                    for (int K=0; K<6; ++K)
                        (K == 0 || K == I || K == J ? Trial.Blue : Trial.Red).Add(Pool[K]);
                    int Gap = FMath::Abs(Total(Trial.Blue)-Total(Trial.Red));
                    if (Gap < Best) { Best = Gap; Chosen = MoveTemp(Trial); }
                }
            }
            return Chosen;
        }
        return {};
    }

    bool ApplyResult(Lineup& Match, Result Outcome)
    {
        if (Match.Blue.Num() != 3 || Match.Red.Num() != 3) return false;
        TArray<Ticket> All = Match.Blue;
        All.Append(Match.Red);
        for (int i=0;i<All.Num();++i)
        {
            if (!Eligible(All[i])) return false;
            for (int j=0;j<i;++j) if (!Compatible(All[i],All[j])) return false;
        }
        const double Actual = Outcome == Result::Blue ? 1. : Outcome == Result::Red ? 0. : .5;
        const double Expected = 1. / (1. + FMath::Pow(10.,(Total(Match.Red)-Total(Match.Blue))/1200.));
        int Shift = FMath::RoundToInt(32. * (Actual - Expected));
        auto Update = [](TArray<Ticket>& Team, int Delta)
        {
            for (Ticket& T : Team)
            {
                T.Skill.Points = FMath::Clamp(T.Skill.Points + Delta,0,4000);
                ++T.Skill.Played;
            }
        };
        Update(Match.Blue, Shift);
        Update(Match.Red, -Shift);
        return true;
    }
}
