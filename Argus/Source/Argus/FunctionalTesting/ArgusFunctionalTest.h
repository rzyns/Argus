// Copyright Karazaa. This is a part of an RTS project called Argus.

#pragma once

#include "ArgusEntity.h"
#include "FunctionalTest.h"
#include "ArgusFunctionalTest.generated.h"

class AArgusActor;
class ADefaultPawn;
class AGameModeBase;

UCLASS()
class ARGUS_API AArgusFunctionalTest : public AFunctionalTest
{
	GENERATED_BODY()

public:
	AArgusFunctionalTest(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

protected:
	struct FArgusSystemsQuiescenceWindow
	{
		TWeakObjectPtr<AGameModeBase> m_systemsDriver = nullptr;
		bool m_restoreSystemsDriverTick = false;
		bool m_canMutateECS = false;
	};

	struct FOwnedArgusEntityCleanupReceipt
	{
		uint16 m_entityId = 0u;
		TArray<uint8> m_identitySnapshot;
		TArray<uint8> m_creationFullStateSnapshot;
		TArray<uint8> m_preDestroyFullStateSnapshot;
	};

	UPROPERTY(EditAnywhere)
	float m_defaultMinimumSecondsPerTestStep = 0.0f;

	virtual bool IsReady_Implementation() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float deltaSeconds) override;
	virtual void PrepareTest() override;
	virtual void StartTest() override;
	virtual void OnTimeout() override;
	virtual void CleanUp() override;

	virtual bool DidArgusFunctionalTestFail() { return false; }
	virtual bool DidCurrentTestStepSucceed() { return false; }
	virtual uint8 GetTotalNumTestSteps() { return 0u; };
	virtual void StartNextTestStep() {};

	virtual bool DidArgusFunctionalTestSucceed();
	virtual void StartArgusFunctionalTest();
	virtual void ConcludeSuccessfulArgusFunctionalTest();
	virtual void ConcludeFailedArgusFunctionalTest();
	virtual void ExitArgusFunctionalTest();

	FArgusSystemsQuiescenceWindow BeginArgusSystemsQuiescence();
	void EndArgusSystemsQuiescence(FArgusSystemsQuiescenceWindow& window);
	bool TrackOwnedArgusEntity(ArgusEntity entity, AArgusActor* boundActor);
	bool FinalizeOwnedArgusEntityIdentity(ArgusEntity entity);
	void StopTrackingOwnedArgusEntity(ArgusEntity entity);
	bool CaptureEntityIdentitySnapshot(ArgusEntity entity, TArray<uint8>& outSnapshot) const;
	bool DoesEntityMatchIdentitySnapshot(uint16 entityId, const TArray<uint8>& identitySnapshot) const;
	const TArray<FOwnedArgusEntityCleanupReceipt>& GetLastOwnedEntityCleanupReceipts() const { return m_lastOwnedEntityCleanupReceipts; }
	void SetMinimumSecondsPerTestStep(float secondsPerTestStep);

	FString m_testSucceededMessage = FString();
	FString m_testFailedMessage = FString();
	uint8 m_testStepIndex = 0;
	float m_currentDeltaSeconds = 0.1f;
	TOptional<float> m_delayBetweenStepsTimer;
	bool m_hasArgusFunctionalTestStarted = false;

private:
	struct FOwnedArgusEntity
	{
		uint16 m_entityId = 0u;
		TWeakObjectPtr<AArgusActor> m_boundActor = nullptr;
		TArray<uint8> m_identitySnapshot;
		TArray<uint8> m_creationFullStateSnapshot;
	};

	void DestroyOwnedArgusEntities();
	void FinishTestStep();

	UPROPERTY(Transient)
	TObjectPtr<ADefaultPawn> m_ownedFunctionalTestingPawn = nullptr;

	TArray<FOwnedArgusEntity> m_ownedArgusEntities;
	TArray<FOwnedArgusEntityCleanupReceipt> m_lastOwnedEntityCleanupReceipts;
	float m_minimumSecondsForCurrentTestStep = 0.0f;
	int32 m_argusSystemsQuiescenceDepth = 0;
	bool m_isArgusTestContextActive = false;
};