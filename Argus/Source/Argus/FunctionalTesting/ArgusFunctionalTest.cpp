// Copyright Karazaa. This is a part of an RTS project called Argus.

#include "ArgusFunctionalTest.h"
#include "ArgusActor.h"
#include "ArgusTesting.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Crc.h"
#include "Serialization/BufferArchive.h"

namespace
{
	template<typename ComponentType>
	void AppendFullComponentSnapshot(ArgusEntity entity, FArchive& archive)
	{
		ComponentType* component = entity.GetComponent<ComponentType>();
		uint8 isPresent = component ? 1u : 0u;
		archive << isPresent;
		if (component)
		{
			component->Serialize(archive);
		}
	}

	template<typename ComponentType>
	void AppendComponentPresence(ArgusEntity entity, FArchive& archive)
	{
		uint8 isPresent = entity.GetComponent<ComponentType>() ? 1u : 0u;
		archive << isPresent;
	}

#define ARGUS_FOR_EACH_COMPONENT(OPERATION) \
	OPERATION(AbilityComponent) \
	OPERATION(ArgusDecalComponent) \
	OPERATION(AvoidanceGroupingComponent) \
	OPERATION(CarrierComponent) \
	OPERATION(CombatComponent) \
	OPERATION(ConstructionComponent) \
	OPERATION(FacingComponent) \
	OPERATION(FlockingComponent) \
	OPERATION(FogOfWarLocationComponent) \
	OPERATION(HealthComponent) \
	OPERATION(IdentityComponent) \
	OPERATION(LODComponent) \
	OPERATION(NavigationComponent) \
	OPERATION(NearbyEntitiesComponent) \
	OPERATION(NearbyObstaclesComponent) \
	OPERATION(ObserversComponent) \
	OPERATION(PassengerComponent) \
	OPERATION(ResourceComponent) \
	OPERATION(ResourceExtractionComponent) \
	OPERATION(SpawningComponent) \
	OPERATION(TargetingComponent) \
	OPERATION(TaskComponent) \
	OPERATION(TimerComponent) \
	OPERATION(TransformComponent) \
	OPERATION(VelocityComponent) \
	OPERATION(AssetLoadingComponent) \
	OPERATION(DecalSystemsSettingsComponent) \
	OPERATION(EffortCoefficientSettingsComponent) \
	OPERATION(FlightTransitionComponent) \
	OPERATION(FogOfWarComponent) \
	OPERATION(GlobalSettingsComponent) \
	OPERATION(InputInterfaceComponent) \
	OPERATION(ReticleComponent) \
	OPERATION(SpatialPartitioningComponent) \
	OPERATION(TeamCommanderCombatDataComponent) \
	OPERATION(TeamCommanderComponent) \
	OPERATION(TeamCommanderResourceDataComponent) \
	OPERATION(WorldReferenceComponent)

	bool BuildFullEntitySnapshot(ArgusEntity entity, TArray<uint8>& outSnapshot)
	{
		outSnapshot.Reset();
		if (!entity)
		{
			return false;
		}

		FBufferArchive archive;
#define APPEND_FULL_SNAPSHOT(ComponentType) AppendFullComponentSnapshot<ComponentType>(entity, archive);
		ARGUS_FOR_EACH_COMPONENT(APPEND_FULL_SNAPSHOT)
#undef APPEND_FULL_SNAPSHOT
		outSnapshot.Append(archive.GetData(), archive.Num());
		return true;
	}

	bool BuildEntityIdentitySnapshot(ArgusEntity entity, TArray<uint8>& outSnapshot)
	{
		outSnapshot.Reset();
		if (!entity)
		{
			return false;
		}

		FBufferArchive archive;
#define APPEND_COMPONENT_PRESENCE(ComponentType) AppendComponentPresence<ComponentType>(entity, archive);
		ARGUS_FOR_EACH_COMPONENT(APPEND_COMPONENT_PRESENCE)
#undef APPEND_COMPONENT_PRESENCE

		// Navigation systems legitimately change paths, targets, locations, velocities,
		// and task states. The fields below are the stable, creation-time identity
		// portion of the complete component snapshot: component shape plus immutable
		// template/record and tuning values.
		if (const TaskComponent* task = entity.GetComponent<TaskComponent>())
		{
			uint32 actorRecordId = task->m_spawnedFromArgusActorRecordId;
			archive << actorRecordId;
		}
		if (const IdentityComponent* identity = entity.GetComponent<IdentityComponent>())
		{
			uint32 factionId = identity->m_factionId;
			uint8 team = static_cast<uint8>(identity->m_team);
			archive << factionId;
			archive << team;
		}
		if (const TargetingComponent* targeting = entity.GetComponent<TargetingComponent>())
		{
			float meleeRange = targeting->m_meleeRange;
			float rangedRange = targeting->m_rangedRange;
			float sightRange = targeting->m_sightRange;
			archive << meleeRange;
			archive << rangedRange;
			archive << sightRange;
		}
		if (const TransformComponent* transform = entity.GetComponent<TransformComponent>())
		{
			float radius = transform->m_radius;
			uint8 flightCapability = static_cast<uint8>(transform->m_flightCapability);
			archive << radius;
			archive << flightCapability;
		}
		if (const VelocityComponent* velocity = entity.GetComponent<VelocityComponent>())
		{
			float desiredSpeed = velocity->m_desiredSpeedUnitsPerSecond;
			float desiredFlightSpeed = velocity->m_desiredFlightSpeedUnitsPerSecond;
			archive << desiredSpeed;
			archive << desiredFlightSpeed;
		}

		outSnapshot.Append(archive.GetData(), archive.Num());
		return true;
	}

	uint32 HashFullEntityState(const TArray<uint8>& snapshot)
	{
		return FCrc::MemCrc32(snapshot.GetData(), snapshot.Num());
	}

#undef ARGUS_FOR_EACH_COMPONENT
}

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
	ExitArgusFunctionalTest();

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
	m_lastOwnedEntityCleanupReceipts.Reset();
	m_testStepIndex = 0u;
	m_delayBetweenStepsTimer.Reset();
	m_minimumSecondsForCurrentTestStep = m_defaultMinimumSecondsPerTestStep;

#if WITH_AUTOMATION_TESTS
	ArgusTesting::StartArgusTest(false);
#endif // WITH_AUTOMATION_TESTS
	m_isArgusTestContextActive = true;
}

void AArgusFunctionalTest::StartTest()
{
	Super::StartTest();
	StartArgusFunctionalTest();
}

void AArgusFunctionalTest::OnTimeout()
{
	Super::OnTimeout();
	ExitArgusFunctionalTest();
}

void AArgusFunctionalTest::CleanUp()
{
	ExitArgusFunctionalTest();
	Super::CleanUp();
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

void AArgusFunctionalTest::ExitArgusFunctionalTest()
{
	DestroyOwnedArgusEntities();

	if (m_isArgusTestContextActive)
	{
#if WITH_AUTOMATION_TESTS
		ArgusTesting::EndArgusTest(false);
#endif // WITH_AUTOMATION_TESTS
		m_isArgusTestContextActive = false;
	}

	m_hasArgusFunctionalTestStarted = false;
}

AArgusFunctionalTest::FArgusSystemsQuiescenceWindow AArgusFunctionalTest::BeginArgusSystemsQuiescence()
{
	FArgusSystemsQuiescenceWindow window;
	if (!IsInGameThread())
	{
		UE_LOG(LogTemp, Error, TEXT("Argus Functional Test refused ECS mutation outside the game thread."));
		return window;
	}

	if (m_argusSystemsQuiescenceDepth > 0)
	{
		++m_argusSystemsQuiescenceDepth;
		window.m_canMutateECS = true;
		return window;
	}

	UWorld* world = GetWorld();
	AGameModeBase* systemsDriver = world ? world->GetAuthGameMode() : nullptr;
	if (systemsDriver)
	{
		window.m_systemsDriver = systemsDriver;
		window.m_restoreSystemsDriverTick = systemsDriver->IsActorTickEnabled();
		if (window.m_restoreSystemsDriverTick)
		{
			systemsDriver->SetActorTickEnabled(false);
		}
	}

	// This executes on the game thread. ArgusGameModeBase::Tick cannot be active on
	// the same thread, and its implementation waits for ArgusSystemsThread before
	// returning. Disabling its tick therefore prevents redispatch while this window
	// is open and proves worker quiescence for Tick, timeout, CleanUp, and EndPlay.
	m_argusSystemsQuiescenceDepth = 1;
	window.m_canMutateECS = true;
	return window;
}

void AArgusFunctionalTest::EndArgusSystemsQuiescence(FArgusSystemsQuiescenceWindow& window)
{
	if (!window.m_canMutateECS || m_argusSystemsQuiescenceDepth <= 0)
	{
		return;
	}

	--m_argusSystemsQuiescenceDepth;
	if (m_argusSystemsQuiescenceDepth == 0 && window.m_restoreSystemsDriverTick)
	{
		if (AGameModeBase* systemsDriver = window.m_systemsDriver.Get())
		{
			if (!systemsDriver->IsActorBeingDestroyed())
			{
				systemsDriver->SetActorTickEnabled(true);
			}
		}
	}
	window.m_canMutateECS = false;
}

bool AArgusFunctionalTest::TrackOwnedArgusEntity(ArgusEntity entity, AArgusActor* boundActor)
{
	if (m_argusSystemsQuiescenceDepth <= 0 || !entity)
	{
		return false;
	}

	const uint16 entityId = entity.GetId();
	if (m_ownedArgusEntities.ContainsByPredicate([entityId](const FOwnedArgusEntity& ownedEntity)
	{
		return ownedEntity.m_entityId == entityId;
	}))
	{
		return false;
	}

	FOwnedArgusEntity& ownedEntity = m_ownedArgusEntities.AddDefaulted_GetRef();
	ownedEntity.m_entityId = entityId;
	ownedEntity.m_boundActor = boundActor;
	BuildEntityIdentitySnapshot(entity, ownedEntity.m_identitySnapshot);
	BuildFullEntitySnapshot(entity, ownedEntity.m_creationFullStateSnapshot);
	return !ownedEntity.m_identitySnapshot.IsEmpty() && !ownedEntity.m_creationFullStateSnapshot.IsEmpty();
}

bool AArgusFunctionalTest::FinalizeOwnedArgusEntityIdentity(ArgusEntity entity)
{
	if (m_argusSystemsQuiescenceDepth <= 0 || !entity)
	{
		return false;
	}

	FOwnedArgusEntity* ownedEntity = m_ownedArgusEntities.FindByPredicate([entityId = entity.GetId()](const FOwnedArgusEntity& candidate)
	{
		return candidate.m_entityId == entityId;
	});
	if (!ownedEntity)
	{
		return false;
	}

	BuildEntityIdentitySnapshot(entity, ownedEntity->m_identitySnapshot);
	BuildFullEntitySnapshot(entity, ownedEntity->m_creationFullStateSnapshot);
	return !ownedEntity->m_identitySnapshot.IsEmpty() && !ownedEntity->m_creationFullStateSnapshot.IsEmpty();
}

void AArgusFunctionalTest::StopTrackingOwnedArgusEntity(ArgusEntity entity)
{
	if (m_argusSystemsQuiescenceDepth <= 0 || !entity)
	{
		return;
	}

	m_ownedArgusEntities.RemoveAll([entityId = entity.GetId()](const FOwnedArgusEntity& ownedEntity)
	{
		return ownedEntity.m_entityId == entityId;
	});
}

bool AArgusFunctionalTest::CaptureEntityIdentitySnapshot(ArgusEntity entity, TArray<uint8>& outSnapshot) const
{
	if (m_argusSystemsQuiescenceDepth <= 0)
	{
		return false;
	}
	return BuildEntityIdentitySnapshot(entity, outSnapshot);
}

bool AArgusFunctionalTest::DoesEntityMatchIdentitySnapshot(uint16 entityId, const TArray<uint8>& identitySnapshot) const
{
	if (m_argusSystemsQuiescenceDepth <= 0 || !ArgusEntity::DoesEntityExist(entityId))
	{
		return false;
	}

	TArray<uint8> currentIdentitySnapshot;
	return BuildEntityIdentitySnapshot(ArgusEntity::RetrieveEntity(entityId), currentIdentitySnapshot) &&
		currentIdentitySnapshot == identitySnapshot;
}

void AArgusFunctionalTest::DestroyOwnedArgusEntities()
{
	if (m_ownedArgusEntities.IsEmpty())
	{
		return;
	}

	FArgusSystemsQuiescenceWindow window = BeginArgusSystemsQuiescence();
	if (!window.m_canMutateECS)
	{
		AddError(TEXT("Argus Functional Test could not establish a systems-thread quiescence window for cleanup."));
		return;
	}

	TArray<FOwnedArgusEntity> unresolvedOwnedEntities;
	for (const FOwnedArgusEntity& ownedEntity : m_ownedArgusEntities)
	{
		if (!ArgusEntity::DoesEntityExist(ownedEntity.m_entityId))
		{
			continue;
		}

		if (!DoesEntityMatchIdentitySnapshot(ownedEntity.m_entityId, ownedEntity.m_identitySnapshot))
		{
			AddError(FString::Printf(TEXT("Argus Functional Test refused to destroy entity %u because its creation identity no longer matches."), ownedEntity.m_entityId));
			unresolvedOwnedEntities.Add(ownedEntity);
			continue;
		}

		ArgusEntity entityToDestroy = ArgusEntity::RetrieveEntity(ownedEntity.m_entityId);
		FOwnedArgusEntityCleanupReceipt& receipt = m_lastOwnedEntityCleanupReceipts.AddDefaulted_GetRef();
		receipt.m_entityId = ownedEntity.m_entityId;
		receipt.m_identitySnapshot = ownedEntity.m_identitySnapshot;
		receipt.m_creationFullStateSnapshot = ownedEntity.m_creationFullStateSnapshot;
		BuildFullEntitySnapshot(entityToDestroy, receipt.m_preDestroyFullStateSnapshot);

		if (AArgusActor* boundActor = ownedEntity.m_boundActor.Get())
		{
			ArgusEntity actorEntity = boundActor->GetEntity();
			if (actorEntity && actorEntity.GetId() == ownedEntity.m_entityId)
			{
				boundActor->SetEntity(ArgusEntity::k_emptyEntity);
			}
		}

		ArgusEntity::DestroyEntity(entityToDestroy);
		UE_LOG
		(
			LogTemp,
			Display,
			TEXT("ARGUS_OWNED_ENTITY_CLEANUP id=%u creation_hash=%08x pre_destroy_hash=%08x destroyed=%s"),
			receipt.m_entityId,
			HashFullEntityState(receipt.m_creationFullStateSnapshot),
			HashFullEntityState(receipt.m_preDestroyFullStateSnapshot),
			ArgusEntity::DoesEntityExist(receipt.m_entityId) ? TEXT("false") : TEXT("true")
		);
	}

	m_ownedArgusEntities = MoveTemp(unresolvedOwnedEntities);
	EndArgusSystemsQuiescence(window);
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