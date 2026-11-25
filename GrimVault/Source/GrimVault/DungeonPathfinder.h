// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

class ADungeonLevelActor;

/**
 * Path finding on the dungeon's tile grid (A*, 8 directions, no cutting past wall corners),
 * so click-to-move needs no runtime NavMesh. Walkable cells are the template's walkable tiles, except
 * cells an AGrimVaultStairs (or the AGrimVaultPit stairs down) fills.
 */
namespace DungeonPathfinder
{
	/**
	 * Finds a path from From to To in world space. OutPoints are the waypoints after From, smoothed
	 * so straight stretches are one segment. When bExactTarget is true the last point is To itself
	 * (the click hit visible floor); otherwise it is the centre of the walkable cell nearest To.
	 * Returns false when no path exists.
	 */
	GRIMVAULT_API bool FindPath(const ADungeonLevelActor& Dungeon, const FVector& From, const FVector& To,
		bool bExactTarget, TArray<FVector>& OutPoints);
}
