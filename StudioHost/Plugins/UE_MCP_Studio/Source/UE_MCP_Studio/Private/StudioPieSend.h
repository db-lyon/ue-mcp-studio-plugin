// Copyright 2026 ue-mcp. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FStudioPieSession
{
	FString Id;
	FString Title;
};

namespace StudioPieSend
{
	// Both callbacks run on the game thread. An empty error means success.
	void List(TFunction<void(TArray<FStudioPieSession>, FString)> Done);

	// An empty id requests a new session when the user submits.
	void Send(FString SessionId, FString Text, TArray64<uint8> Png, TFunction<void(FString)> Done);
}
