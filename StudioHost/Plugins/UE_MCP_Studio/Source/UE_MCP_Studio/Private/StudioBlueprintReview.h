// Copyright 2026 ue-mcp. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class SWidget;
class UBlueprint;

/**
 * Review with Studio (ue-mcp-studio#24): a bar with a Review with Studio
 * button on top of every Blueprint Diff window, and "Review changes with
 * Studio" on Blueprints in the Content Browser. Each sends the two versions to
 * POST /v1/ext/studio/review/blueprint, which runs blueprint(diff) and opens
 * a session asking for findings that link to their nodes.
 */
class FStudioBlueprintReview
{
public:
	static void Startup();
	static void Shutdown();

	/** The request body: the older version as assetPath and the newer as otherPath, or one Blueprint against the source control head. */
	static FString RequestBody(const FString& OldPath, const FString& NewPath, const FString& Label);

	/**
	 * The Blueprints a Blueprint Diff window shows, older first: the ones its panels name, in the order
	 * the window lays them out, with a version loaded for the diff (a /Temp package) taken as the older.
	 */
	static TArray<UBlueprint*> BlueprintsIn(const TSharedRef<SWidget>& DiffWidget);
};
