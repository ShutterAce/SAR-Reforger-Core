[BaseContainerProps(), SCR_ContainerActionTitle()]
class DXTR_ActionIncrementCounterByGroupSize : SCR_ScenarioFrameworkActionBase
{
	[Attribute(desc: "Counter to increment (Optional if this action is attached on Counter)")]
	string m_sCounterName;

	[Attribute("1", UIWidgets.EditBox, desc: "Seconds to wait before counting, so the group has time to fill with members", params: "0 inf")]
	float m_fCountDelay;

	[Attribute("0", UIWidgets.CheckBox, desc: "Print what was counted to the log")]
	bool m_bDebugLogging;

	//------------------------------------------------------------------------------------------------
	override void OnActivate(IEntity object)
	{
		if (!CanActivate())
			return;

		SCR_ScenarioFrameworkLogicCounter logicCounter;
		if (SCR_StringHelper.IsEmptyOrWhiteSpace(m_sCounterName))
		{
			if (!object)
			{
				PrintFormat("ScenarioFramework Action: Logic Counter not found for Action %1", this, LogLevel.ERROR);
				return;
			}

			logicCounter = SCR_ScenarioFrameworkLogicCounter.Cast(object);
			if (!logicCounter)
			{
				PrintFormat("ScenarioFramework Action: Logic Counter %1 not found for Action %2", object.GetName(), this, LogLevel.ERROR);
				return;
			}
		}
		else
		{
			IEntity entity = GetGame().GetWorld().FindEntityByName(m_sCounterName);
			if (!entity)
			{
				PrintFormat("ScenarioFramework Action: Could not find %1 for Action %2", m_sCounterName, this, LogLevel.ERROR);
				return;
			}

			logicCounter = SCR_ScenarioFrameworkLogicCounter.Cast(entity);
			if (!logicCounter)
			{
				PrintFormat("ScenarioFramework Action: Logic Counter %1 not found for Action %2", m_sCounterName, this, LogLevel.ERROR);
				return;
			}
		}

		if (m_fCountDelay <= 0)
			CountAndIncrement(object, logicCounter);
		else
			GetGame().GetCallqueue().CallLater(CountAndIncrement, m_fCountDelay * 1000, false, object, logicCounter);
	}

	//------------------------------------------------------------------------------------------------
	protected void CountAndIncrement(IEntity object, SCR_ScenarioFrameworkLogicCounter logicCounter)
	{
		if (!logicCounter)
			return;

		int amount = GetGroupSize(object);

		if (m_bDebugLogging)
		{
			string className = "null";
			if (object)
				className = object.ClassName();

			PrintFormat("[DXTR_IncrementByGroupSize] object class '%1', counted %2", className, amount, level: LogLevel.NORMAL);
		}

		logicCounter.OnInput(amount, object);
	}

	//------------------------------------------------------------------------------------------------
	// Falls back to 1 if no group can be found, which matches the vanilla behavior
	protected int GetGroupSize(IEntity object)
	{
		if (!object)
			return 1;

		SCR_ScenarioFrameworkSlotAI slot = SCR_ScenarioFrameworkSlotAI.Cast(object.FindComponent(SCR_ScenarioFrameworkSlotAI));
		if (!slot)
		{
			if (m_bDebugLogging)
				PrintFormat("[DXTR_IncrementByGroupSize] no AI slot component on '%1'", object.GetName(), level: LogLevel.NORMAL);
			return 1;
		}

		IEntity spawned = slot.GetSpawnedEntity();
		AIGroup group = AIGroup.Cast(spawned);

		if (!group && spawned)
		{
			// Slot may hold a single character instead of a group
			AIControlComponent control = AIControlComponent.Cast(spawned.FindComponent(AIControlComponent));
			if (control)
			{
				AIAgent agent = control.GetControlAIAgent();
				if (agent)
					group = agent.GetParentGroup();
			}
		}

		if (!group)
		{
			if (m_bDebugLogging)
			{
				string spawnedClass = "null";
				if (spawned)
					spawnedClass = spawned.ClassName();

				PrintFormat("[DXTR_IncrementByGroupSize] '%1' no group found; GetSpawnedEntity returned: %2", object.GetName(), spawnedClass, level: LogLevel.NORMAL);
			}
			return 1;
		}
		
		array<AIAgent> agents = {};
		group.GetAgents(agents);

		if (m_bDebugLogging)
			PrintFormat("[DXTR_IncrementByGroupSize] '%1' group has %2 agent(s) at t=%3", object.GetName(), agents.Count(), GetGame().GetWorld().GetWorldTime(), level: LogLevel.NORMAL);

		return Math.Max(1, agents.Count());
	}
}