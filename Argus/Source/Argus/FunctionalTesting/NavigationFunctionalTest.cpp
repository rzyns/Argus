// Copyright Karazaa. This is a part of an RTS project called Argus.

#include "NavigationFunctionalTest.h"
#include "RecordDefinitions/ArgusActorRecord.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	const FName k_navigationOwnershipProbeRerunReason(TEXT("ArgusNavigationOwnershipProbe"));
}

ANavigationFunctionalTest::ANavigationFunctionalTest(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	TestLabel = k_testName;
}

void ANavigationFunctionalTest::BeginPlay()
{
	Super::BeginPlay();
	m_isForcedPreparationTimeoutEnabled = FParse::Param(FCommandLine::Get(), TEXT("ArgusNavigationForcePreparationTimeout"));
	m_isForcedTimeoutThenRerunEnabled = FParse::Param(FCommandLine::Get(), TEXT("ArgusNavigationForceTimeoutThenRerun"));
	m_isOwnershipProbeEnabled = m_isForcedPreparationTimeoutEnabled || m_isForcedTimeoutThenRerunEnabled ||
		FParse::Param(FCommandLine::Get(), TEXT("ArgusNavigationOwnershipProbe"));
	if (m_isForcedPreparationTimeoutEnabled || m_isForcedTimeoutThenRerunEnabled)
	{
		PreparationTimeLimit = 0.25f;
	}

	if (m_isOwnershipProbeEnabled && !m_isForcedPreparationTimeoutEnabled)
	{
		AddRerun(k_navigationOwnershipProbeRerunReason);
	}
}

void ANavigationFunctionalTest::EnsureArgusActorEntityBindings()
{
	m_fixtureSetupFailureMessage.Reset();
	if (!m_argusActor.IsValid() || !m_goalEntityActor.IsValid())
	{
		return;
	}

	const TWeakObjectPtr<AArgusActor> fixtureActors[] = {m_argusActor, m_goalEntityActor};
	ArgusEntity fixtureEntities[] = {m_argusActor->GetEntity(), m_goalEntityActor->GetEntity()};
	const TCHAR* fixtureActorNames[] = {TEXT("m_argusActor"), TEXT("m_goalEntityActor")};
	const bool needsEntityCreation[] = {!fixtureEntities[0], !fixtureEntities[1]};
	if (!needsEntityCreation[0] && !needsEntityCreation[1] && !m_isOwnershipProbeEnabled)
	{
		return;
	}

	UArgusActorRecord* actorRecord = LoadObject<UArgusActorRecord>
	(
		nullptr,
		TEXT("/Game/StaticData/ArgusActorRecords/ArgusActor_NavigationTest.ArgusActor_NavigationTest")
	);
	if (!actorRecord)
	{
		m_fixtureSetupFailureMessage = TEXT("Navigation fixture could not load ArgusActor_NavigationTest.");
		return;
	}

	UArgusEntityTemplate* entityTemplate = actorRecord->m_entityTemplate.LoadAndStorePtr();
	if (!entityTemplate)
	{
		m_fixtureSetupFailureMessage = TEXT("Navigation fixture ArgusActor_NavigationTest has no loadable entity template.");
		return;
	}

	FArgusSystemsQuiescenceWindow window = BeginArgusSystemsQuiescence();
	if (!window.m_canMutateECS)
	{
		m_fixtureSetupFailureMessage = TEXT("Navigation fixture could not quiesce the Argus systems worker before ECS creation.");
		return;
	}

	if (m_isOwnershipProbeEnabled && GetCurrentRerunReason() != k_navigationOwnershipProbeRerunReason && !m_hasProbeSentinel)
	{
		ArgusEntity singletonEntity = ArgusEntity::GetSingletonEntity();
		m_hasProbeSentinel = singletonEntity && CaptureEntityIdentitySnapshot(singletonEntity, m_probeSentinelIdentitySnapshot);
		if (m_hasProbeSentinel)
		{
			m_probeSentinelEntityId = singletonEntity.GetId();
		}
		else
		{
			m_fixtureSetupFailureMessage = TEXT("Navigation ownership probe could not snapshot the pre-existing singleton sentinel.");
		}
	}

	if (m_isOwnershipProbeEnabled && m_fixtureSetupFailureMessage.IsEmpty())
	{
		FActorSpawnParameters spawnParameters;
		spawnParameters.ObjectFlags |= RF_Transient;
		spawnParameters.Owner = this;
		spawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		m_probeOwnedActor = GetWorld()->SpawnActor<AArgusActor>
		(
			AArgusActor::StaticClass(),
			FVector(0.0f, 0.0f, -10000.0f),
			FRotator::ZeroRotator,
			spawnParameters
		);
		ArgusEntity probeOwnedEntity = entityTemplate->MakeEntity();
		if (!m_probeOwnedActor || !probeOwnedEntity || !TrackOwnedArgusEntity(probeOwnedEntity, m_probeOwnedActor))
		{
			if (probeOwnedEntity)
			{
				StopTrackingOwnedArgusEntity(probeOwnedEntity);
				probeOwnedEntity.Destroy();
			}
			if (m_probeOwnedActor)
			{
				m_probeOwnedActor->Destroy();
				m_probeOwnedActor = nullptr;
			}
			m_fixtureSetupFailureMessage = TEXT("Navigation ownership probe could not create its synchronized owned entity.");
		}
		else
		{
			TransformComponent* transformComponent = probeOwnedEntity.GetComponent<TransformComponent>();
			TaskComponent* taskComponent = probeOwnedEntity.GetComponent<TaskComponent>();
			if (!transformComponent || !taskComponent)
			{
				StopTrackingOwnedArgusEntity(probeOwnedEntity);
				probeOwnedEntity.Destroy();
				m_probeOwnedActor->Destroy();
				m_probeOwnedActor = nullptr;
				m_fixtureSetupFailureMessage = TEXT("Navigation ownership probe entity is missing required identity components.");
			}
			else
			{
				transformComponent->m_location = m_probeOwnedActor->GetActorLocation();
				taskComponent->m_spawnedFromArgusActorRecordId = actorRecord->m_id;
				m_probeOwnedActor->SetEntity(probeOwnedEntity);
				if (!FinalizeOwnedArgusEntityIdentity(probeOwnedEntity))
				{
					m_fixtureSetupFailureMessage = TEXT("Navigation ownership probe could not finalize its owned entity identity.");
				}
				m_createdFixtureEntityIdsThisRun.Add(probeOwnedEntity.GetId());
			}
		}
	}

	bool createdEntities[] = {false, false};
	for (int32 fixtureIndex = 0; fixtureIndex < UE_ARRAY_COUNT(fixtureActors) && m_fixtureSetupFailureMessage.IsEmpty(); ++fixtureIndex)
	{
		if (!needsEntityCreation[fixtureIndex])
		{
			continue;
		}

		fixtureEntities[fixtureIndex] = entityTemplate->MakeEntity();
		createdEntities[fixtureIndex] = !!fixtureEntities[fixtureIndex];
		if (!fixtureEntities[fixtureIndex])
		{
			m_fixtureSetupFailureMessage = FString::Printf
			(
				TEXT("Navigation fixture failed to create a backing ArgusEntity for %s."),
				fixtureActorNames[fixtureIndex]
			);
			break;
		}

		// Ownership is recorded immediately after MakeEntity and before the entity is
		// published to an actor or the systems driver can resume.
		if (!TrackOwnedArgusEntity(fixtureEntities[fixtureIndex], fixtureActors[fixtureIndex].Get()))
		{
			m_fixtureSetupFailureMessage = FString::Printf
			(
				TEXT("Navigation fixture could not record synchronized ownership for %s."),
				fixtureActorNames[fixtureIndex]
			);
			break;
		}
		m_createdFixtureEntityIdsThisRun.Add(fixtureEntities[fixtureIndex].GetId());

		const TCHAR* missingComponentName = nullptr;
		if (!fixtureEntities[fixtureIndex].GetComponent<TaskComponent>())
		{
			missingComponentName = TEXT("TaskComponent");
		}
		else if (!fixtureEntities[fixtureIndex].GetComponent<TargetingComponent>())
		{
			missingComponentName = TEXT("TargetingComponent");
		}
		else if (!fixtureEntities[fixtureIndex].GetComponent<NavigationComponent>())
		{
			missingComponentName = TEXT("NavigationComponent");
		}
		else if (!fixtureEntities[fixtureIndex].GetComponent<TransformComponent>())
		{
			missingComponentName = TEXT("TransformComponent");
		}
		else if (!fixtureEntities[fixtureIndex].GetComponent<VelocityComponent>())
		{
			missingComponentName = TEXT("VelocityComponent");
		}

		if (missingComponentName)
		{
			m_fixtureSetupFailureMessage = FString::Printf
			(
				TEXT("Navigation fixture template entity for %s is missing %s."),
				fixtureActorNames[fixtureIndex],
				missingComponentName
			);
			break;
		}

		TransformComponent* transformComponent = fixtureEntities[fixtureIndex].GetComponent<TransformComponent>();
		TaskComponent* taskComponent = fixtureEntities[fixtureIndex].GetComponent<TaskComponent>();
		transformComponent->m_location = fixtureActors[fixtureIndex]->GetActorLocation();
		taskComponent->m_spawnedFromArgusActorRecordId = actorRecord->m_id;
		fixtureActors[fixtureIndex]->SetEntity(fixtureEntities[fixtureIndex]);
		if (!FinalizeOwnedArgusEntityIdentity(fixtureEntities[fixtureIndex]))
		{
			m_fixtureSetupFailureMessage = FString::Printf
			(
				TEXT("Navigation fixture could not finalize ownership identity for %s."),
				fixtureActorNames[fixtureIndex]
			);
			break;
		}
	}

	if (!m_fixtureSetupFailureMessage.IsEmpty())
	{
		for (int32 fixtureIndex = 0; fixtureIndex < UE_ARRAY_COUNT(fixtureEntities); ++fixtureIndex)
		{
			if (!createdEntities[fixtureIndex] || !fixtureEntities[fixtureIndex])
			{
				continue;
			}

			ArgusEntity actorEntity = fixtureActors[fixtureIndex]->GetEntity();
			if (actorEntity && actorEntity.GetId() == fixtureEntities[fixtureIndex].GetId())
			{
				fixtureActors[fixtureIndex]->SetEntity(ArgusEntity::k_emptyEntity);
			}
			StopTrackingOwnedArgusEntity(fixtureEntities[fixtureIndex]);
			fixtureEntities[fixtureIndex].Destroy();
		}
		m_createdFixtureEntityIdsThisRun.Reset();
	}

	EndArgusSystemsQuiescence(window);
}

void ANavigationFunctionalTest::PrepareTest()
{
	if (GetCurrentRerunReason() == k_navigationOwnershipProbeRerunReason)
	{
		VerifySequentialCleanupBeforeRerun();
	}

	Super::PrepareTest();
	m_createdFixtureEntityIdsThisRun.Reset();
	EnsureArgusActorEntityBindings();
}

bool ANavigationFunctionalTest::IsReady_Implementation()
{
	if (!Super::IsReady_Implementation())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] Navigation fixture world is not ready for FunctionalTesting."), ARGUS_FUNCNAME);
		return false;
	}

	if (ShouldForcePreparationTimeout())
	{
		m_testFailedMessage = TEXT("Navigation ownership probe intentionally forced a preparation timeout.");
		return false;
	}

	return !UpdateReadinessFailureMessage();
}

bool ANavigationFunctionalTest::ShouldForcePreparationTimeout() const
{
	return m_isForcedPreparationTimeoutEnabled ||
		(m_isForcedTimeoutThenRerunEnabled && GetCurrentRerunReason() != k_navigationOwnershipProbeRerunReason);
}

void ANavigationFunctionalTest::OnTimeout()
{
	if (!IsReady_Implementation())
	{
		FinishTest(EFunctionalTestResult::Failed, *m_testFailedMessage);
		ExitArgusFunctionalTest();
		return;
	}

	Super::OnTimeout();
}

void ANavigationFunctionalTest::ExitArgusFunctionalTest()
{
	Super::ExitArgusFunctionalTest();
	ReportOwnedCleanupForCurrentRun();
}

void ANavigationFunctionalTest::VerifySequentialCleanupBeforeRerun()
{
	FArgusSystemsQuiescenceWindow window = BeginArgusSystemsQuiescence();
	bool ownedIdentitiesAreAbsent = window.m_canMutateECS;
	if (window.m_canMutateECS)
	{
		for (const FOwnedArgusEntityCleanupReceipt& receipt : GetLastOwnedEntityCleanupReceipts())
		{
			ownedIdentitiesAreAbsent &= !DoesEntityMatchIdentitySnapshot(receipt.m_entityId, receipt.m_identitySnapshot);
		}
	}

	const bool sentinelWasPreserved = window.m_canMutateECS && m_hasProbeSentinel &&
		DoesEntityMatchIdentitySnapshot(m_probeSentinelEntityId, m_probeSentinelIdentitySnapshot);
	const bool didSequentialProbePass = ownedIdentitiesAreAbsent && sentinelWasPreserved &&
		!GetLastOwnedEntityCleanupReceipts().IsEmpty();
	LogMessage(FString::Printf
	(
		TEXT("ARGUS_NAV_OWNERSHIP_PROBE sequential_same_world=%s owned_identity_absent=%s sentinel_preserved=%s receipts=%d"),
		didSequentialProbePass ? TEXT("PASS") : TEXT("FAIL"),
		ownedIdentitiesAreAbsent ? TEXT("true") : TEXT("false"),
		sentinelWasPreserved ? TEXT("true") : TEXT("false"),
		GetLastOwnedEntityCleanupReceipts().Num()
	));

	if (!didSequentialProbePass)
	{
		AddError(TEXT("Navigation ownership probe detected cross-test ECS leakage or sentinel damage."));
	}
	EndArgusSystemsQuiescence(window);
}

void ANavigationFunctionalTest::ReportOwnedCleanupForCurrentRun()
{
	if (!m_isOwnershipProbeEnabled || m_createdFixtureEntityIdsThisRun.IsEmpty())
	{
		return;
	}

	FArgusSystemsQuiescenceWindow window = BeginArgusSystemsQuiescence();
	bool ownedIdentitiesAreAbsent = window.m_canMutateECS;
	if (window.m_canMutateECS)
	{
		for (const FOwnedArgusEntityCleanupReceipt& receipt : GetLastOwnedEntityCleanupReceipts())
		{
			ownedIdentitiesAreAbsent &= !DoesEntityMatchIdentitySnapshot(receipt.m_entityId, receipt.m_identitySnapshot);
		}
	}
	const bool sentinelWasPreserved = window.m_canMutateECS && m_hasProbeSentinel &&
		DoesEntityMatchIdentitySnapshot(m_probeSentinelEntityId, m_probeSentinelIdentitySnapshot);
	const bool receiptCountMatches = GetLastOwnedEntityCleanupReceipts().Num() == m_createdFixtureEntityIdsThisRun.Num();
	const bool didCleanupPass = ownedIdentitiesAreAbsent && sentinelWasPreserved && receiptCountMatches;
	LogMessage(FString::Printf
	(
		TEXT("ARGUS_NAV_OWNERSHIP_PROBE cleanup=%s forced_timeout=%s owned_identity_absent=%s sentinel_preserved=%s receipts=%d expected=%d"),
		didCleanupPass ? TEXT("PASS") : TEXT("FAIL"),
		ShouldForcePreparationTimeout() ? TEXT("true") : TEXT("false"),
		ownedIdentitiesAreAbsent ? TEXT("true") : TEXT("false"),
		sentinelWasPreserved ? TEXT("true") : TEXT("false"),
		GetLastOwnedEntityCleanupReceipts().Num(),
		m_createdFixtureEntityIdsThisRun.Num()
	));

	if (!didCleanupPass)
	{
		AddError(TEXT("Navigation ownership probe cleanup did not preserve explicit ownership boundaries."));
	}
	EndArgusSystemsQuiescence(window);
	if (m_probeOwnedActor)
	{
		m_probeOwnedActor->Destroy();
		m_probeOwnedActor = nullptr;
	}
	m_createdFixtureEntityIdsThisRun.Reset();
}

bool ANavigationFunctionalTest::UpdateReadinessFailureMessage()
{
	if (!m_fixtureSetupFailureMessage.IsEmpty())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] %s"), ARGUS_FUNCNAME, *m_fixtureSetupFailureMessage);
		return true;
	}

	const UWorld* world = GetWorld();
	if (!world)
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] Navigation fixture has no valid world."), ARGUS_FUNCNAME);
		return true;
	}

	if (!world->HasBegunPlay())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] Navigation fixture world has not begun play."), ARGUS_FUNCNAME);
		return true;
	}

	if (!m_argusActor.IsValid())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] Navigation fixture is missing m_argusActor."), ARGUS_FUNCNAME);
		return true;
	}

	if (!m_goalEntityActor.IsValid())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] Navigation fixture is missing m_goalEntityActor."), ARGUS_FUNCNAME);
		return true;
	}

	if (!m_goalLocationActor.IsValid())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] Navigation fixture is missing m_goalLocationActor."), ARGUS_FUNCNAME);
		return true;
	}

	ArgusEntity argusEntity = m_argusActor->GetEntity();
	if (!argusEntity)
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_argusActor has no valid backing ArgusEntity."), ARGUS_FUNCNAME);
		return true;
	}

	if (!argusEntity.GetComponent<TaskComponent>())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_argusActor backing ArgusEntity is missing TaskComponent."), ARGUS_FUNCNAME);
		return true;
	}

	if (!argusEntity.GetComponent<TargetingComponent>())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_argusActor backing ArgusEntity is missing TargetingComponent."), ARGUS_FUNCNAME);
		return true;
	}

	if (!argusEntity.GetComponent<NavigationComponent>())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_argusActor backing ArgusEntity is missing NavigationComponent."), ARGUS_FUNCNAME);
		return true;
	}

	if (!argusEntity.GetComponent<TransformComponent>())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_argusActor backing ArgusEntity is missing TransformComponent."), ARGUS_FUNCNAME);
		return true;
	}

	if (!argusEntity.GetComponent<VelocityComponent>())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_argusActor backing ArgusEntity is missing VelocityComponent."), ARGUS_FUNCNAME);
		return true;
	}

	ArgusEntity goalEntity = m_goalEntityActor->GetEntity();
	if (!goalEntity)
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_goalEntityActor has no valid backing ArgusEntity."), ARGUS_FUNCNAME);
		return true;
	}

	if (!goalEntity.GetComponent<TaskComponent>())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_goalEntityActor backing ArgusEntity is missing TaskComponent."), ARGUS_FUNCNAME);
		return true;
	}

	if (!goalEntity.GetComponent<TargetingComponent>())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_goalEntityActor backing ArgusEntity is missing TargetingComponent."), ARGUS_FUNCNAME);
		return true;
	}

	if (!goalEntity.GetComponent<NavigationComponent>())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_goalEntityActor backing ArgusEntity is missing NavigationComponent."), ARGUS_FUNCNAME);
		return true;
	}

	if (!goalEntity.GetComponent<TransformComponent>())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_goalEntityActor backing ArgusEntity is missing TransformComponent."), ARGUS_FUNCNAME);
		return true;
	}

	if (!goalEntity.GetComponent<VelocityComponent>())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] m_goalEntityActor backing ArgusEntity is missing VelocityComponent."), ARGUS_FUNCNAME);
		return true;
	}

	return false;
}

bool ANavigationFunctionalTest::DidArgusFunctionalTestFail()
{
	if (!m_argusActor.IsValid())
	{
		m_testFailedMessage = FString::Printf
		(
			TEXT("[%s] Failed test due to invalid setup. %s must be a valid reference."),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(m_argusActor)
		);
		return true;
	}

	if (!m_goalLocationActor.IsValid())
	{
		m_testFailedMessage = FString::Printf
		(
			TEXT("[%s] Failed test due to invalid setup. %s must be a valid reference."),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(m_goalLocationActor)
		);
		return true;
	}

	if (!m_goalEntityActor.IsValid())
	{
		m_testFailedMessage = FString::Printf
		(
			TEXT("[%s] Failed test due to invalid setup. %s must be a valid reference."),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(m_goalEntityActor)
		);
		return true;
	}

	ArgusEntity argusEntity = m_argusActor->GetEntity();
	if (!argusEntity)
	{
		m_testFailedMessage = FString::Printf
		(
			TEXT("[%s] Failed test due to %s not having a valid backing %s."),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(m_argusActor),
			ARGUS_NAMEOF(ArgusEntity)
		);
		return true;
	}

	TaskComponent* taskComponent = argusEntity.GetComponent<TaskComponent>();
	if (!taskComponent)
	{
		m_testFailedMessage = FString::Printf
		(
			TEXT("[%s] Failed test due to %s not having a valid backing %s."),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(argusEntity),
			ARGUS_NAMEOF(TaskComponent)
		);
		return true;
	}

	TargetingComponent* targetingComponent = argusEntity.GetComponent<TargetingComponent>();
	if (!targetingComponent)
	{
		m_testFailedMessage = FString::Printf
		(
			TEXT("[%s] Failed test due to %s not having a valid backing %s."),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(argusEntity),
			ARGUS_NAMEOF(TargetingComponent)
		);
		return true;
	}

	NavigationComponent* navigationComponent = argusEntity.GetComponent<NavigationComponent>();
	if (!navigationComponent)
	{
		m_testFailedMessage = FString::Printf
		(
			TEXT("[%s] Failed test due to %s not having a valid backing %s."),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(argusEntity),
			ARGUS_NAMEOF(navigationComponent)
		);
		return true;
	}

	return false;
}

bool ANavigationFunctionalTest::DidCurrentTestStepSucceed()
{
	switch (m_testStepIndex)
	{
		case 0u:
			return DidNavigationToLocationTestStepSucceed();
		case 1u:
			return DidNavigationToEntityTestStepSucceed();
		case 2u:
			return DidNavigationThroughWaypointsTestStepSucceed();
		default:
			break;
	}
	return false;
}

void ANavigationFunctionalTest::StartNextTestStep()
{
	switch (m_testStepIndex)
	{
		case 0u:
			StartNavigationToLocationTestStep();
			break;
		case 1u:
			StartNavigationToEntityTestStep();
			break;
		case 2u:
			StartNavigationThroughWaypointsTestStep();
			break;
		default:
			break;
	}
}

void ANavigationFunctionalTest::StartNavigationToLocationTestStep()
{
	StartStep(TEXT("Navigate to Location"));

	if (DidArgusFunctionalTestFail())
	{
		ConcludeFailedArgusFunctionalTest();
		return;
	}

	ArgusEntity argusEntity = m_argusActor->GetEntity();
	TaskComponent* taskComponent = argusEntity.GetComponent<TaskComponent>();
	TargetingComponent* targetingComponent = argusEntity.GetComponent<TargetingComponent>();

	if (taskComponent && targetingComponent)
	{
		targetingComponent->m_targetLocation = m_goalLocationActor->GetActorLocation();
		taskComponent->m_movementState = EMovementState::ProcessMoveToLocationCommand;
	}
	else
	{
		m_testFailedMessage = FString::Printf
		(
			TEXT("[%s] Failed test due to invalid setup. Missing %s Components."),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(ArgusEntity)
		);
		ConcludeFailedArgusFunctionalTest();
	}
}

void ANavigationFunctionalTest::StartNavigationToEntityTestStep()
{
	StartStep(TEXT("Navigate to Entity"));

	if (DidArgusFunctionalTestFail())
	{
		ConcludeFailedArgusFunctionalTest();
		return;
	}

	ArgusEntity argusEntity = m_argusActor->GetEntity();
	TaskComponent* taskComponent = argusEntity.GetComponent<TaskComponent>();
	TargetingComponent* targetingComponent = argusEntity.GetComponent<TargetingComponent>();
	ArgusEntity goalEntity = m_goalEntityActor->GetEntity();
	TaskComponent* goalTaskComponent = goalEntity.GetComponent<TaskComponent>();
	TargetingComponent* goalTargetingComponent = goalEntity.GetComponent<TargetingComponent>();

	if (taskComponent && targetingComponent && goalTaskComponent && goalTargetingComponent)
	{
		goalTargetingComponent->m_targetLocation = m_goalLocationActor->GetActorLocation();
		goalTaskComponent->m_movementState = EMovementState::ProcessMoveToLocationCommand;
		targetingComponent->m_targetEntityId = goalEntity.GetId();
		taskComponent->m_movementState = EMovementState::ProcessMoveToEntityCommand;
	}
	else
	{
		m_testFailedMessage = FString::Printf
		(
			TEXT("[%s] Failed test due to invalid setup. Missing %s Components."),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(ArgusEntity)
		);
		ConcludeFailedArgusFunctionalTest();
	}
}

void ANavigationFunctionalTest::StartNavigationThroughWaypointsTestStep()
{
	const float waypointDistanceOffset = 300.0f;

	StartStep(TEXT("Navigate through waypoints."));

	if (DidArgusFunctionalTestFail())
	{
		ConcludeFailedArgusFunctionalTest();
		return;
	}

	FVector location = m_goalLocationActor->GetActorLocation();
	m_waypoint0 = location;
	m_waypoint1 = location;
	m_waypoint2 = location;

	m_waypoint0.X += waypointDistanceOffset;
	m_waypoint1.Y += waypointDistanceOffset;
	m_waypoint2.X -= waypointDistanceOffset;

	ArgusEntity argusEntity = m_argusActor->GetEntity();
	TaskComponent* taskComponent = argusEntity.GetComponent<TaskComponent>();
	TargetingComponent* targetingComponent = argusEntity.GetComponent<TargetingComponent>();
	NavigationComponent* navigationComponent = argusEntity.GetComponent<NavigationComponent>();

	if (taskComponent && targetingComponent && navigationComponent)
	{
		targetingComponent->m_targetLocation = m_waypoint0;
		navigationComponent->m_queuedWaypoints.PushLast(NavigationWaypoint(m_waypoint1));
		navigationComponent->m_queuedWaypoints.PushLast(NavigationWaypoint(m_waypoint2));
		taskComponent->m_movementState = EMovementState::ProcessMoveToLocationCommand;
	}
	else
	{
		m_testFailedMessage = FString::Printf
		(
			TEXT("[%s] Failed test due to invalid setup. Missing %s Components."),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(ArgusEntity)
		);
		ConcludeFailedArgusFunctionalTest();
	}
}

bool ANavigationFunctionalTest::DidNavigationToLocationTestStepSucceed()
{
	if (FVector::DistSquared(m_argusActor->GetActorLocation(), m_goalLocationActor->GetActorLocation()) < FMath::Square(m_successDistance))
	{
		return true;
	}

	return false;
}

bool ANavigationFunctionalTest::DidNavigationToEntityTestStepSucceed()
{
	if (FVector::DistSquared(m_argusActor->GetActorLocation(), m_goalEntityActor->GetActorLocation()) < FMath::Square(400.0f))
	{
		return true;
	}

	return false;
}

bool ANavigationFunctionalTest::DidNavigationThroughWaypointsTestStepSucceed()
{
	if (FVector::DistSquared(m_argusActor->GetActorLocation(), m_waypoint2) < FMath::Square(m_successDistance))
	{
		m_testSucceededMessage = FString::Printf
		(
			TEXT("[%s] %s successfully reached goal targets!"),
			ARGUS_FUNCNAME,
			ARGUS_NAMEOF(m_argusActor)
		);
		return true;
	}

	return false;
}