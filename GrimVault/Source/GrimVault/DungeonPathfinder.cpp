// Fill out your copyright notice in the Description page of Project Settings.

#include "DungeonPathfinder.h"

#include "Algo/Reverse.h"
#include "DungeonLevelActor.h"

namespace
{
	/** How far (in cells) to look for a walkable cell when a point lands on a wall or void cell. */
	constexpr int32 SnapRadius = 2;

	bool NearestWalkable(const ADungeonLevelActor& Dungeon, const FVector& World, FIntPoint& OutCell)
	{
		const FIntPoint Cell = Dungeon.WorldToCell(World);
		double BestDistance = TNumericLimits<double>::Max();
		bool bFound = false;
		for (int32 DY = -SnapRadius; DY <= SnapRadius; ++DY)
		{
			for (int32 DX = -SnapRadius; DX <= SnapRadius; ++DX)
			{
				const FIntPoint Candidate = Cell + FIntPoint(DX, DY);
				if (!Dungeon.IsWalkable(Candidate))
				{
					continue;
				}
				const double Distance = FVector::DistSquared2D(Dungeon.CellCentre(Candidate), World);
				if (Distance < BestDistance)
				{
					BestDistance = Distance;
					OutCell = Candidate;
					bFound = true;
				}
			}
		}
		return bFound;
	}

	/**
	 * True when every cell under the straight line between two world points is walkable. A's own
	 * cell is allowed: the mover may stand on the floor beside a thin wall, inside a wall cell.
	 */
	bool IsLineWalkable(const ADungeonLevelActor& Dungeon, const FVector& A, const FVector& B, double CellSize)
	{
		const FIntPoint StartCell = Dungeon.WorldToCell(A);
		const double Length = FVector::Dist2D(A, B);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length / (CellSize * 0.25)));
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const FIntPoint Cell = Dungeon.WorldToCell(FMath::Lerp(A, B, double(Step) / Steps));
			if (Cell != StartCell && !Dungeon.IsWalkable(Cell))
			{
				return false;
			}
		}
		return true;
	}

	struct FOpenNode
	{
		int32 Index;
		double Score;
		bool operator<(const FOpenNode& Other) const { return Score < Other.Score; }
	};
}

bool DungeonPathfinder::FindPath(const ADungeonLevelActor& Dungeon, const FVector& From, const FVector& To,
	bool bExactTarget, TArray<FVector>& OutPoints)
{
	OutPoints.Reset();
	const FIntPoint Grid = Dungeon.GetGridSize();
	FIntPoint Start;
	FIntPoint Goal;
	if (Grid.X <= 0 || !NearestWalkable(Dungeon, From, Start) || !NearestWalkable(Dungeon, To, Goal))
	{
		return false;
	}

	auto ToIndex = [&Grid](const FIntPoint& Cell) { return Cell.Y * Grid.X + Cell.X; };
	auto ToCell = [&Grid](int32 Index) { return FIntPoint(Index % Grid.X, Index / Grid.X); };
	auto Heuristic = [&Goal](const FIntPoint& Cell)
	{
		// Octile distance: exact for 8-direction moves with diagonal cost sqrt(2).
		const int32 DX = FMath::Abs(Cell.X - Goal.X);
		const int32 DY = FMath::Abs(Cell.Y - Goal.Y);
		return double(FMath::Max(DX, DY)) + (UE_SQRT_2 - 1.0) * FMath::Min(DX, DY);
	};

	const int32 CellCount = Grid.X * Grid.Y;
	TArray<double> Cost;
	Cost.Init(TNumericLimits<double>::Max(), CellCount);
	TArray<int32> Parent;
	Parent.Init(INDEX_NONE, CellCount);
	TArray<FOpenNode> Open;

	Cost[ToIndex(Start)] = 0.0;
	Open.HeapPush({ ToIndex(Start), Heuristic(Start) });

	const FIntPoint Directions[] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1} };
	bool bReached = false;
	while (Open.Num() > 0)
	{
		FOpenNode Node;
		Open.HeapPop(Node);
		const FIntPoint Cell = ToCell(Node.Index);
		if (Cell == Goal)
		{
			bReached = true;
			break;
		}
		if (Node.Score > Cost[Node.Index] + Heuristic(Cell) + UE_KINDA_SMALL_NUMBER)
		{
			continue; // stale entry
		}
		for (const FIntPoint& Direction : Directions)
		{
			const FIntPoint Next = Cell + Direction;
			if (!Dungeon.IsWalkable(Next))
			{
				continue;
			}
			const bool bDiagonal = Direction.X != 0 && Direction.Y != 0;
			// Moving diagonally past a wall corner would clip it.
			if (bDiagonal && (!Dungeon.IsWalkable(Cell + FIntPoint(Direction.X, 0)) || !Dungeon.IsWalkable(Cell + FIntPoint(0, Direction.Y))))
			{
				continue;
			}
			const double NextCost = Cost[Node.Index] + (bDiagonal ? UE_SQRT_2 : 1.0);
			const int32 NextIndex = ToIndex(Next);
			if (NextCost < Cost[NextIndex])
			{
				Cost[NextIndex] = NextCost;
				Parent[NextIndex] = Node.Index;
				Open.HeapPush({ NextIndex, NextCost + Heuristic(Next) });
			}
		}
	}
	if (!bReached)
	{
		return false;
	}

	// Cell centres from start to goal, at the mover's height.
	TArray<FVector> Points;
	for (int32 Index = ToIndex(Goal); Index != INDEX_NONE; Index = Parent[Index])
	{
		const FVector Centre = Dungeon.CellCentre(ToCell(Index));
		Points.Add(FVector(Centre.X, Centre.Y, From.Z));
	}
	Algo::Reverse(Points);
	Points.Insert(From, 0);
	if (bExactTarget)
	{
		Points.Last() = FVector(To.X, To.Y, From.Z);
	}

	// Skip waypoints while the straight line to a later one stays on walkable cells.
	const double CellSize = FVector::Dist2D(Dungeon.CellCentre(FIntPoint(0, 0)), Dungeon.CellCentre(FIntPoint(1, 0)));
	int32 Current = 0;
	while (Current < Points.Num() - 1)
	{
		int32 Furthest = Current + 1;
		for (int32 Candidate = Points.Num() - 1; Candidate > Current + 1; --Candidate)
		{
			if (IsLineWalkable(Dungeon, Points[Current], Points[Candidate], CellSize))
			{
				Furthest = Candidate;
				break;
			}
		}
		OutPoints.Add(Points[Furthest]);
		Current = Furthest;
	}
	return true;
}
