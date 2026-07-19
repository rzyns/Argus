// Copyright Karazaa. This is a part of an RTS project called Argus.

#include "ArgusFunctionalTest.h"
#include "ArgusECSConstants.h"
#include "ArgusEntity.h"
#include "ArgusTesting.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"

AArgusFunctionalTest::AArgusFunctionalTest(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
}

void AArgusFunctionalTest::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(true);

	UWorld* world = GetWorld();
	if (AGameModeBase* gameMode = world ? world->GetAuthGameMode() : nullptr)
	{
		// ArgusGameModeBase joins the systems worker before its tick returns. Making
		// this test tick afterwards gives normal test completion a quiescent ECS.
		AddTickPrerequisiteActor(gameMode);
	}

	APlayerController* playerController = world ? world->GetFirstPlayerController() : nullptr;
	if (!HasAuthority() || !playerController || playerController->GetPawnOrSpectator())
	{
		return;
	}

	FActorSpawnParameters spawnParameters;
	spawnParameters.ObjectFlags |= RF_Transient;
	spawnParameters.Owner = this;
	spawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	m_ownedFunctionalTestingPawn = world->SpawnActor<ADefaultPawn>
	(
		ADefaultPawn::StaticClass(),
		FVector::ZeroVector,
		FRotator::ZeroRotator,
		spawnParameters
	);
	if (m_ownedFunctionalTestingPawn)
	{
		playerController->Possess(m_ownedFunctionalTestingPawn);
		if (playerController->GetPawn() != m_ownedFunctionalTestingPawn)
		{
			m_ownedFunctionalTestingPawn->Destroy();
			m_ownedFunctionalTestingPawn = nullptr;
		}
	}
}

void AArgusFunctionalTest::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (m_ownedFunctionalTestingPawn)
	{
		if (AController* controller = m_ownedFunctionalTestingPawn->GetController())
		{
			controller->UnPossess();
		}
		m_ownedFunctionalTestingPawn->Destroy();
		m_ownedFunctionalTestingPawn = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

bool AArgusFunctionalTest::IsReady_Implementation()
{
	const UWorld* world = GetWorld();
	return world && world->HasBegunPlay() && Super::IsReady_Implementation();
}

void AArgusFunctionalTest::Tick(float deltaSeconds)
{
	Super::Tick(deltaSeconds);
	m_currentDeltaSeconds = deltaSeconds;

	if (!m_hasArgusFunctionalTestStarted)
	{
		return;
	}

	if (DidArgusFunctionalTestFail())
	{
		ConcludeFailedArgusFunctionalTest();
		return;
	}

	if (DidArgusFunctionalTestSucceed())
	{
		ConcludeSuccessfulArgusFunctionalTest();
	}
}

void AArgusFunctionalTest::PrepareTest()
{
	Super::PrepareTest();
	CaptureExistingArgusEntities();

#if WITH_AUTOMATION_TESTS
	ArgusTesting::StartArgusTest(false);
#endif // WITH_AUTOMATION_TESTS
}

void AArgusFunctionalTest::StartTest()
{
	Super::StartTest();
	StartArgusFunctionalTest();
}

void AArgusFunctionalTest::OnTimeout()
{
	Super::OnTimeout();
	ExitArgusFunctionalTest(false);
}

bool AArgusFunctionalTest::DidArgusFunctionalTestSucceed()
{
	if (DidCurrentTestStepSucceed())
	{
		if (m_minimumSecondsForCurrentTestStep > 0.0f && !m_delayBetweenStepsTimer.IsSet())
		{
			m_delayBetweenStepsTimer = m_minimumSecondsForCurrentTestStep;
			return false;
		}

		if (m_delayBetweenStepsTimer.IsSet() && m_delayBetweenStepsTimer.GetValue() > 0.0f)
		{
			m_delayBetweenStepsTimer = m_delayBetweenStepsTimer.GetValue() - m_currentDeltaSeconds;
			return false;
		}

		if (m_testStepIndex >= GetTotalNumTestSteps() - 1)
		{
			return true;
		}

		FinishTestStep();
	}

	return false;
}

void AArgusFunctionalTest::StartArgusFunctionalTest()
{
	m_hasArgusFunctionalTestStarted = true;
	StartNextTestStep();
}

void AArgusFunctionalTest::ConcludeSuccessfulArgusFunctionalTest()
{
	FinishTest(EFunctionalTestResult::Succeeded, *m_testSucceededMessage);
	ExitArgusFunctionalTest();
}

void AArgusFunctionalTest::ConcludeFailedArgusFunctionalTest()
{
	FinishTest(EFunctionalTestResult::Failed, *m_testFailedMessage);
	ExitArgusFunctionalTest();
}

void AArgusFunctionalTest::ExitArgusFunctionalTest(bool shouldFlushEntities)
{
#if WITH_AUTOMATION_TESTS
	ArgusTesting::EndArgusTest(false);
#endif // WITH_AUTOMATION_TESTS

	if (shouldFlushEntities)
	{
		// BeginPlay makes this actor tick after the GameMode tick, which has joined
		// the Argus systems worker. Remove only entities created by this test so the
		// world-level singleton/team entities remain valid for the next GameMode tick.
		TArray<uint16> entitiesToDestroy;
		for (uint32 entityId = 0u; entityId < ArgusECSConstants::k_maxEntities; ++entityId)
		{
			const uint16 narrowedEntityId = static_cast<uint16>(entityId);
			if (ArgusEntity::DoesEntityExist(narrowedEntityId) && !m_entitiesExistingAtTestStart.Contains(narrowedEntityId))
			{
				entitiesToDestroy.Add(narrowedEntityId);
			}
		}

		for (uint16 entityId : entitiesToDestroy)
		{
			ArgusEntity::DestroyEntity(entityId);
		}
	}

	m_hasArgusFunctionalTestStarted = false;
}

void AArgusFunctionalTest::CaptureExistingArgusEntities()
{
	m_entitiesExistingAtTestStart.Reset();
	for (uint32 entityId = 0u; entityId < ArgusECSConstants::k_maxEntities; ++entityId)
	{
		const uint16 narrowedEntityId = static_cast<uint16>(entityId);
		if (ArgusEntity::DoesEntityExist(narrowedEntityId))
		{
			m_entitiesExistingAtTestStart.Add(narrowedEntityId);
		}
	}
}

void AArgusFunctionalTest::SetMinimumSecondsPerTestStep(float secondsPerTestStep)
{
	m_minimumSecondsForCurrentTestStep = secondsPerTestStep;
}

void AArgusFunctionalTest::FinishTestStep()
{
	m_minimumSecondsForCurrentTestStep = m_defaultMinimumSecondsPerTestStep;
	m_testStepIndex++;
	FinishStep();
	m_delayBetweenStepsTimer.Reset();
	StartNextTestStep();
}