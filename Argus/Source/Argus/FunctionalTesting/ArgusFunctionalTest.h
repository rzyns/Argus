// Copyright Karazaa. This is a part of an RTS project called Argus.

#pragma once

#include "FunctionalTest.h"
#include "ArgusFunctionalTest.generated.h"

class ADefaultPawn;

UCLASS()
class ARGUS_API AArgusFunctionalTest : public AFunctionalTest
{
	GENERATED_BODY()

public:
	AArgusFunctionalTest(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

protected:
	UPROPERTY(EditAnywhere)
	float m_defaultMinimumSecondsPerTestStep = 0.0f;

	virtual bool IsReady_Implementation()	override;
	virtual void BeginPlay()				override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float deltaSeconds)	override;
	virtual void PrepareTest()			override;
	virtual void StartTest()				override;
	virtual void OnTimeout()				override;

	virtual bool    DidArgusFunctionalTestFail()		{ return false; }
	virtual bool    DidCurrentTestStepSucceed()			{ return false; }
	virtual uint8   GetTotalNumTestSteps()				{ return 0u; };
	virtual void    StartNextTestStep()					{};

	virtual bool DidArgusFunctionalTestSucceed();
	virtual void StartArgusFunctionalTest();
	virtual void ConcludeSuccessfulArgusFunctionalTest();
	virtual void ConcludeFailedArgusFunctionalTest();
	virtual void ExitArgusFunctionalTest(bool shouldFlushEntities = true);

	void SetMinimumSecondsPerTestStep(float secondsPerTestStep);

	FString m_testSucceededMessage = FString();
	FString m_testFailedMessage = FString();
	uint8 m_testStepIndex = 0;
	float m_currentDeltaSeconds = 0.1f;
	TOptional<float> m_delayBetweenStepsTimer;
	bool m_hasArgusFunctionalTestStarted = false;

private:
	void CaptureExistingArgusEntities();
	void FinishTestStep();

	UPROPERTY(Transient)
	TObjectPtr<ADefaultPawn> m_ownedFunctionalTestingPawn = nullptr;

	TSet<uint16> m_entitiesExistingAtTestStart;
	float m_minimumSecondsForCurrentTestStep = 0.0f;
};