// Copyright Project Borealis

#pragma once

#include "CoreMinimal.h"

#include "HAL/Runnable.h"

#include <atomic>

#include "ISourceControlProvider.h"
#include "ISourceControlOperation.h"

/**
 *
 */
class FGitSourceControlRunner : public FRunnable
{
public:
	FGitSourceControlRunner();

	// Destructor
	virtual ~FGitSourceControlRunner() override;

	bool Init() override;
	uint32 Run() override;
	void Stop() override;
	void OnSourceControlOperationComplete(const FSourceControlOperationRef& InOperation, ECommandResult::Type InResult);
	/** Start a tracked refresh now (game thread). Returns false if one is already running or we're paused. */
	bool TryStartRefresh();

	/**
	 * Stop spawning background refreshes until a matching Resume() call. Pauses are counted, so nested
	 * Pause()/Resume() pairs from overlapping operations are fine. Must be called on the game thread.
	 */
	void Pause();

	/** Release one Pause(). Background refreshes start again once every Pause() has been released. Must be paired with a Pause(). Unpaired calls are ignored. */
	void Resume();

	bool IsPaused() const;

	/**
	 * Cancel the in-flight background refresh, if any, so its status results are discarded instead of being
	 * written over the state cache. Must be called on the game thread.
	 */
	void CancelCurrentRefresh();

private:
	FRunnableThread* Thread;
	FEvent* StopEvent;
	bool bRunThread;
	std::atomic<bool> bRefreshSpawned;
	std::atomic<int32> PauseCount;
	/** The background fetch currently queued on the provider. Only accessed on the game thread. */
	TSharedPtr<ISourceControlOperation, ESPMode::ThreadSafe> CurrentRefreshOperation;
};
