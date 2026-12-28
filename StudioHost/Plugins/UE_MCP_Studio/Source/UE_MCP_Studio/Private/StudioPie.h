// Copyright 2026 ue-mcp. All Rights Reserved.

#pragma once

namespace StudioPie
{
	/** False outside PIE, so the same command can open Ask Studio. */
	bool Open();
	bool Cancel();
	void Shutdown();
}
