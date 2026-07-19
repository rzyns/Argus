// Copyright Karazaa. This is a part of an RTS project called Argus.

#include "NavigationFunctionalTest.h"
#include "RecordDefinitions/ArgusActorRecord.h"
#include "Kismet/GameplayStatics.h"

ANavigationFunctionalTest::ANavigationFunctionalTest(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	TestLabel = k_testName;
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
	if (!needsEntityCreation[0] && !needsEntityCreation[1])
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

	bool createdEntities[] = {false, false};
	for (int32 fixtureIndex = 0; fixtureIndex < UE_ARRAY_COUNT(fixtureActors); ++fixtureIndex)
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
	}

	if (!m_fixtureSetupFailureMessage.IsEmpty())
	{
		for (int32 fixtureIndex = 0; fixtureIndex < UE_ARRAY_COUNT(fixtureEntities); ++fixtureIndex)
		{
			if (createdEntities[fixtureIndex] && fixtureEntities[fixtureIndex])
			{
				fixtureEntities[fixtureIndex].Destroy();
			}
		}
		return;
	}

	for (int32 fixtureIndex = 0; fixtureIndex < UE_ARRAY_COUNT(fixtureActors); ++fixtureIndex)
	{
		if (!createdEntities[fixtureIndex])
		{
			continue;
		}

		TransformComponent* transformComponent = fixtureEntities[fixtureIndex].GetComponent<TransformComponent>();
		TaskComponent* taskComponent = fixtureEntities[fixtureIndex].GetComponent<TaskComponent>();
		transformComponent->m_location = fixtureActors[fixtureIndex]->GetActorLocation();
		taskComponent->m_spawnedFromArgusActorRecordId = actorRecord->m_id;
		fixtureActors[fixtureIndex]->SetEntity(fixtureEntities[fixtureIndex]);
	}
}

void ANavigationFunctionalTest::PrepareTest()
{
	Super::PrepareTest();
	EnsureArgusActorEntityBindings();
}

bool ANavigationFunctionalTest::IsReady_Implementation()
{
	if (!Super::IsReady_Implementation())
	{
		m_testFailedMessage = FString::Printf(TEXT("[%s] Navigation fixture world is not ready for FunctionalTesting."), ARGUS_FUNCNAME);
		return false;
	}

	return !UpdateReadinessFailureMessage();
}

void ANavigationFunctionalTest::OnTimeout()
{
	if (!IsReady_Implementation())
	{
		FinishTest(EFunctionalTestResult::Failed, *m_testFailedMessage);
		ExitArgusFunctionalTest(false);
		return;
	}

	Super::OnTimeout();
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