// NexoTrain crate open action. Continuous, no item in hands, on the locked crate only.
class ActionNT_OpenCrateCB : ActionContinuousBaseCB
{
	override void CreateActionComponent()
	{
		float seconds = NT_Config.CrateOpenS();
		NT_LockedCrate crate = null;
		if (m_ActionData.m_Target)
			crate = NT_LockedCrate.Cast(m_ActionData.m_Target.GetObject());
		if (crate)
			seconds = crate.NT_OpenSeconds();
		m_ActionData.m_ActionComponent = new CAContinuousTime(seconds);
	}
}

class ActionNT_OpenCrate : ActionContinuousBase
{
	void ActionNT_OpenCrate()
	{
		m_CallbackClass = ActionNT_OpenCrateCB;
		m_CommandUID = DayZPlayerConstants.CMD_ACTIONMOD_OPENITEM;
		m_CommandUIDProne = DayZPlayerConstants.CMD_ACTIONFB_OPENITEM;
		m_SpecialtyWeight = UASoftSkillsWeight.ROUGH_LOW;
		m_Text = "#STR_NT_OPEN_CRATE";
	}

	override void CreateConditionComponents()
	{
		m_ConditionItem = new CCINone();
		m_ConditionTarget = new CCTNonRuined(UAMaxDistances.DEFAULT);
	}

	override bool HasProneException()
	{
		return true;
	}

	override typename GetInputType()
	{
		return ContinuousInteractActionInput;
	}

	static int OpenerIdFor(PlayerBase player)
	{
		if (!player)
			return 0;
		PlayerIdentity identity = player.GetIdentity();
		if (!identity)
			return 1;
		int idValue = NT_RouteHash.FromText(identity.GetPlainId());
		if (idValue < 0)
			idValue = -idValue;
		if (idValue == 0)
			idValue = 1;
		return idValue;
	}

	override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
	{
		if (!player || !target)
			return false;
		NT_LockedCrate crate = NT_LockedCrate.Cast(target.GetObject());
		if (!crate)
			return false;
		if (!crate.NT_IsLocked())
			return false;
		return true;
	}

	override void OnStartServer(ActionData action_data)
	{
		super.OnStartServer(action_data);
		if (!action_data || !action_data.m_Player)
			return;
		NT_TrainService service = NT_TrainService.GetInstance();
		if (!service || !service.CrateService())
		{
			action_data.m_State = UA_CANCEL;
			return;
		}
		NT_LockedCrate crate = NT_LockedCrate.Cast(action_data.m_Target.GetObject());
		if (!crate || crate != service.CrateService().Crate())
		{
			action_data.m_State = UA_CANCEL;
			return;
		}
		string reason = "";
		int openerId = OpenerIdFor(action_data.m_Player);
		if (!service.CrateService().BeginOpen(action_data.m_Player.GetPosition(), openerId, reason))
			action_data.m_State = UA_CANCEL;
	}

	override void OnFinishProgressServer(ActionData action_data)
	{
		if (!action_data || !action_data.m_Player)
			return;
		NT_TrainService service = NT_TrainService.GetInstance();
		if (!service || !service.CrateService())
			return;
		string reason = "";
		int openerId = OpenerIdFor(action_data.m_Player);
		service.CrateService().FinishOpen(action_data.m_Player.GetPosition(), openerId, reason);
	}

	override void OnEndServer(ActionData action_data)
	{
		super.OnEndServer(action_data);
		if (!action_data || !action_data.m_Player)
			return;
		if (action_data.m_State == UA_FINISHED)
			return;
		NT_TrainService service = NT_TrainService.GetInstance();
		if (!service || !service.CrateService())
			return;
		int openerId = OpenerIdFor(action_data.m_Player);
		service.CrateService().CancelOpen(openerId);
	}
}
