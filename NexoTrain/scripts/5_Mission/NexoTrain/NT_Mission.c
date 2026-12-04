// NexoTrain mission hooks. The server service starts after mission start and ticks on update.
modded class MissionServer
{
	ref NT_TrainService m_NT_Service;

	override void OnMissionStart()
	{
		super.OnMissionStart();
		// The server hides the wrecks from NT_TrainService.Start, and only when the service
		// starts: a world mismatch or a missing route removes nothing (F7 section 5).
		m_NT_Service = NT_TrainService.EnsureInstance();
		GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(this.NT_StartTrainService, 4000, false);
	}

	void NT_StartTrainService()
	{
		NT_TrainService service = NT_TrainService.EnsureInstance();
		if (service)
			service.Start();
	}

	override void OnUpdate(float timeslice)
	{
		super.OnUpdate(timeslice);
		NT_TrainService service = NT_TrainService.GetInstance();
		if (service)
			service.Tick();
	}
}

// Client pose lives on NT_Car_Base (F3C): synced keyframe, clock estimator and one transform per
// rendered frame. OnNetworkTransformUpdate returns the same pose when a network update arrives.
modded class MissionGameplay
{
	bool m_NT_ClockPingStarted = false;
	ref NT_PoseDiag m_NT_PoseDiag;

	override void OnInit()
	{
		super.OnInit();
		// The WRP wreck is a static object on every client too. It is hidden only for a
		// route that exists and targets the running world, as on the server (F7 section 5).
		string stem = NT_Config.ActiveRouteStem();
		if (NT_RouteLoader.CompatibleWithWorld(stem))
			NT_WreckRemover.Run(stem);
		if (GetGame().IsServer())
			return;
		if (m_NT_ClockPingStarted)
			return;
		m_NT_ClockPingStarted = true;
		if (NT_Config.PoseDiag() > 0)
			m_NT_PoseDiag = new NT_PoseDiag;
		GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(this.NT_ClockPingTick, 1000, false);
	}

	override void OnUpdate(float timeslice)
	{
		super.OnUpdate(timeslice);
		if (GetGame().IsServer())
			return;
		if (m_NT_PoseDiag)
			m_NT_PoseDiag.BeforeFrame();
		NT_Car_Base.NT_ClientFrameAll();
		NT_LockedCrate.NT_ClientFrameCrate();
		NT_WreckRemover.ClientFrameWrecks();
		if (m_NT_PoseDiag)
			m_NT_PoseDiag.AfterFrame(timeslice);
	}

	// Clock ping, F3C_SPEC section 3 v1.1: one Param1 per ping is the allowed allocation.
	void NT_ClockPingTick()
	{
		if (GetGame().IsServer())
			return;
		Param1<int> pingParam = new Param1<int>(GetGame().GetTime());
		GetGame().RPCSingleParam(null, NT_RPC_CLOCK_PING, pingParam, false);
		GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(this.NT_ClockPingTick, 1000, false);
	}
}
