// Copyright Project Borealis

#include "GitSourceControlRunner.h"

#include "GitSourceControlModule.h"
#include "GitSourceControlProvider.h"
#include "GitSourceControlOperations.h"

#include "Async/Async.h"

FGitSourceControlRunner::FGitSourceControlRunner()
{
	bRunThread = true;
	bRefreshSpawned = false;
	PauseCount = 0;
	StopEvent = FPlatformProcess::GetSynchEventFromPool(true);
	Thread = FRunnableThread::Create(this, TEXT("GitSourceControlRunner"));
}

FGitSourceControlRunner::~FGitSourceControlRunner()
{
	if (Thread)
	{
		Thread->Kill();
		delete StopEvent;
		delete Thread;
	}
}

bool FGitSourceControlRunner::Init()
{
	return true;
}

uint32 FGitSourceControlRunner::Run()
{
	while (bRunThread)
	{
		StopEvent->Wait(30000);
		if (!bRunThread)
		{
			break;
		}
		
		if (!bRefreshSpawned && !IsPaused())
		{
			AsyncTask(ENamedThreads::GameThread, []
			{
				if (FGitSourceControlModule* GitSourceControl = FGitSourceControlModule::GetThreadSafe())
				{
					GitSourceControl->GetProvider().TryStartBackgroundRefresh();
				}
			});
		}
	}

	return 0;
}

void FGitSourceControlRunner::OnSourceControlOperationComplete(const FSourceControlOperationRef& InOperation, ECommandResult::Type InResult)
{
	if (CurrentRefreshOperation.Get() == &InOperation.Get())
	{
		CurrentRefreshOperation.Reset();
		// Mark task as done
		bRefreshSpawned = false;
	}
}

bool FGitSourceControlRunner::TryStartRefresh()
{
	if (bRefreshSpawned || IsPaused())
	{
		return false;
	}
	FGitSourceControlModule* GitSourceControl = FGitSourceControlModule::GetThreadSafe();
	if (!GitSourceControl)
	{
		return false;
	}
	FGitSourceControlProvider& Provider = GitSourceControl->GetProvider();

	bRefreshSpawned = true;
	TSharedRef<FGitFetch, ESPMode::ThreadSafe> RefreshOperation = ISourceControlOperation::Create<FGitFetch>();
	RefreshOperation->bUpdateStatus = true;
	CurrentRefreshOperation = RefreshOperation;

#if ENGINE_MAJOR_VERSION >= 5
	const ECommandResult::Type Result = Provider.Execute(RefreshOperation, FSourceControlChangelistPtr(),
		FGitSourceControlModule::GetEmptyStringArray(), EConcurrency::Asynchronous,
		FSourceControlOperationComplete::CreateRaw(&Provider, &FGitSourceControlProvider::OnBackgroundRefreshComplete));
#else
	const ECommandResult::Type Result = Provider.Execute(RefreshOperation,
		FGitSourceControlModule::GetEmptyStringArray(), EConcurrency::Asynchronous,
		FSourceControlOperationComplete::CreateRaw(&Provider, &FGitSourceControlProvider::OnBackgroundRefreshComplete));
#endif
	
	if (Result != ECommandResult::Succeeded)
	{
		bRefreshSpawned = false;
		CurrentRefreshOperation.Reset();
	}
	return Result == ECommandResult::Succeeded;
}

void FGitSourceControlRunner::Stop()
{
	bRunThread = false;
	StopEvent->Trigger();
}

void FGitSourceControlRunner::Pause()
{
	++PauseCount;
}

void FGitSourceControlRunner::Resume()
{
	if(PauseCount > 0) 
	{
		--PauseCount;
	}
}

bool FGitSourceControlRunner::IsPaused() const
{
	return PauseCount.load() > 0;
}

void FGitSourceControlRunner::CancelCurrentRefresh()
{
	if (!CurrentRefreshOperation.IsValid())
	{
		return;
	}
	FGitSourceControlModule* GitSourceControl = FGitSourceControlModule::GetThreadSafe();
	if (!GitSourceControl)
	{
		return;
	}
	GitSourceControl->GetProvider().CancelOperation(CurrentRefreshOperation.ToSharedRef());
}
