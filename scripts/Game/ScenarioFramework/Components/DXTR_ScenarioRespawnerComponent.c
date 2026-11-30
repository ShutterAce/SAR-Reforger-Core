[ComponentEditorProps(category: "GameScripted/ScenarioFramework/Components", description: "Respawns defeated Scenario Framework AI and object slots beneath an Area, Layer, or Slot")]
class DXTR_ScenarioRespawnerComponentClass : ScriptComponentClass
{
}

	// Based on Nodely_AreaRespawnerComponent by "-The-Last-Knight-" at https://discord.gg/vHHBgyXbFk, but rewritten to support both AI and non-AI slots, and to work on Areas, Layers, or individual Slots. Also adds options for ignoring Task layers and restoring destroyed non-AI objects/vehicles.

class DXTR_ScenarioRespawnerComponent : ScriptComponent
{
	[Attribute("1", UIWidgets.CheckBox, desc: "Start monitoring when the mission starts", category: "Respawner")]
	protected bool m_bEnabled;

	[Attribute("30", UIWidgets.EditBox, desc: "Seconds to wait after wave defeat before respawning", params: "0 inf", category: "Respawner")]
	protected float m_fRespawnDelay;

	[Attribute("-1", UIWidgets.EditBox, desc: "Maximum replacement waves (-1 = unlimited)", params: "-1 inf 1", category: "Respawner")]
	protected int m_iMaximumRespawns;

	[Attribute("2", UIWidgets.EditBox, desc: "Seconds between defeat checks", params: "0.2 inf", category: "Respawner")]
	protected float m_fCheckInterval;

	[Attribute("0", UIWidgets.CheckBox, desc: "Also require non-AI objects/vehicles to be destroyed before wave counts as defeated", category: "Respawner")]
	protected bool m_bRequireObjectsDestroyed;

	[Attribute("1", UIWidgets.CheckBox, desc: "Restore destroyed non-AI objects/vehicles when the wave respawns", category: "Respawner")]
	protected bool m_bRestoreDestroyedObjects;

	[Attribute("0", UIWidgets.CheckBox, desc: "Ignore child Task layers (prevents resetting active objectives)", category: "Respawner")]
	protected bool m_bIgnoreTaskLayers;

	[Attribute("0", UIWidgets.CheckBox, desc: "Print setup and wave events to the log", category: "Respawner")]
	protected bool m_bDebugLogging;

	// How many times to retry slot collection if children have not spawned yet, and how long to wait between tries
	protected static const int COLLECT_MAX_ATTEMPTS = 10;
	protected static const int COLLECT_RETRY_MS = 1000;

	// SCR_ScenarioFrameworkLayerBase is the common base class for Areas, Layers, and Slots
	protected SCR_ScenarioFrameworkLayerBase m_RootLayer;

	// Single list of all managed slots; m_aIsAI[i] tells whether m_aSlots[i] is an AI slot
	protected ref array<SCR_ScenarioFrameworkSlotBase> m_aSlots = {};
	protected ref array<bool> m_aIsAI = {};

	protected int m_iRespawnsUsed;
	protected int m_iCheckIntervalMs;
	protected int m_iRespawnDelayMs;
	protected int m_iCollectAttempts;
	protected int m_iAICount;
	protected int m_iObjectCount;
	protected bool m_bPaused;
	protected bool m_bRespawnPending;
	protected bool m_bPollingActive;
	protected bool m_bInitialized;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		// Skip World Editor and clients entirely: nothing is scheduled where it can't be used
		if (!GetGame().InPlayMode() || !Replication.IsServer())
			return;

		GetGame().GetCallqueue().CallLater(InitializeRespawner, 0, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void InitializeRespawner()
	{
		SCR_ScenarioFrameworkSystem system = SCR_ScenarioFrameworkSystem.GetInstance();
		if (!system || !system.IsMaster())
			return;

		IEntity owner = GetOwner();
		if (!owner)
			return;

		// Works on Areas, Layers, and individual Slots because all inherit from SCR_ScenarioFrameworkLayerBase
		m_RootLayer = SCR_ScenarioFrameworkLayerBase.Cast(owner.FindComponent(SCR_ScenarioFrameworkLayerBase));
		if (!m_RootLayer)
		{
			PrintFormat("[DXTR_Respawner] '%1' requires SCR_ScenarioFrameworkArea, Layer, or Slot component", owner.GetName(), level: LogLevel.ERROR);
			return;
		}

		CollectManagedSlots();

		// Children may not exist yet (Scenario Framework spawns them progressively), so retry before giving up
		if (!HasMonitorableSlots())
		{
			m_iCollectAttempts++;
			if (m_iCollectAttempts < COLLECT_MAX_ATTEMPTS)
			{
				GetGame().GetCallqueue().CallLater(InitializeRespawner, COLLECT_RETRY_MS, false);
				return;
			}

			PrintFormat("[DXTR_Respawner] '%1' found no valid AI or object slots to monitor after %2 attempts", owner.GetName(), m_iCollectAttempts, level: LogLevel.WARNING);
			return;
		}

		m_iCheckIntervalMs = Math.Max(200, m_fCheckInterval * 1000);
		m_iRespawnDelayMs = Math.Max(0, m_fRespawnDelay * 1000);
		m_bInitialized = true;

		if (m_bDebugLogging)
			PrintFormat("[DXTR_Respawner] '%1' initialized: %2 AI slot(s), %3 Object slot(s)", owner.GetName(), m_iAICount, m_iObjectCount, level: LogLevel.NORMAL);

		if (m_bEnabled && !m_bPaused)
			StartPolling();
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasMonitorableSlots()
	{
		return m_iAICount > 0 || (m_bRequireObjectsDestroyed && m_iObjectCount > 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void CollectManagedSlots()
	{
		m_aSlots.Clear();
		m_aIsAI.Clear();
		m_iAICount = 0;
		m_iObjectCount = 0;

		// Case 1: Component is attached directly to a single Slot (AI or Object)
		SCR_ScenarioFrameworkSlotBase directSlot = SCR_ScenarioFrameworkSlotBase.Cast(m_RootLayer);
		if (directSlot)
		{
			RegisterSlot(directSlot);
			return;
		}

		// Case 2: Component is attached to an Area or Layer.
		// GetAllLayers() on each direct child returns that child's full subtree, and the hierarchy is a tree,
		// so no slot is visited twice and no de-duplication set is needed.
		array<SCR_ScenarioFrameworkLayerBase> children = {};
		array<SCR_ScenarioFrameworkLayerBase> descendants = {};

		m_RootLayer.GetChildren(children);
		foreach (SCR_ScenarioFrameworkLayerBase child : children)
		{
			if (!child)
				continue;

			if (m_bIgnoreTaskLayers && SCR_ScenarioFrameworkLayerTask.Cast(child))
				continue;

			// Immediate child is a Slot: slots have no child layers worth traversing
			SCR_ScenarioFrameworkSlotBase childSlot = SCR_ScenarioFrameworkSlotBase.Cast(child);
			if (childSlot)
			{
				RegisterSlot(childSlot);
				continue;
			}

			// Otherwise traverse descendant layers
			descendants.Clear();
			child.GetAllLayers(descendants);
			foreach (SCR_ScenarioFrameworkLayerBase desc : descendants)
			{
				if (!desc)
					continue;

				if (m_bIgnoreTaskLayers && SCR_ScenarioFrameworkLayerTask.Cast(desc))
					continue;

				SCR_ScenarioFrameworkSlotBase descSlot = SCR_ScenarioFrameworkSlotBase.Cast(desc);
				if (descSlot)
					RegisterSlot(descSlot);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void RegisterSlot(SCR_ScenarioFrameworkSlotBase slot)
	{
		bool isAI = SCR_ScenarioFrameworkSlotAI.Cast(slot) != null;

		m_aSlots.Insert(slot);
		m_aIsAI.Insert(isAI);

		if (isAI)
			m_iAICount++;
		else
			m_iObjectCount++;
	}

	//------------------------------------------------------------------------------------------------
	protected bool CanRun()
	{
		return m_bInitialized && m_bEnabled && !m_bPaused;
	}

	//------------------------------------------------------------------------------------------------
	protected bool HasRespawnsLeft()
	{
		return m_iMaximumRespawns < 0 || m_iRespawnsUsed < m_iMaximumRespawns;
	}

	//------------------------------------------------------------------------------------------------
	protected void StartPolling()
	{
		if (m_bPollingActive || !m_bInitialized)
			return;

		m_bPollingActive = true;
		GetGame().GetCallqueue().CallLater(CheckForDefeatedWave, m_iCheckIntervalMs, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void StopPolling()
	{
		if (!m_bPollingActive)
			return;

		m_bPollingActive = false;
		GetGame().GetCallqueue().Remove(CheckForDefeatedWave);
	}

	//------------------------------------------------------------------------------------------------
	protected void CheckForDefeatedWave()
	{
		if (!CanRun() || m_bRespawnPending)
			return;

		if (!HasRespawnsLeft())
		{
			StopPolling();
			return;
		}

		if (!IsWaveDefeated())
			return;

		// Pause polling while waiting for respawn timer to fire (saves CPU ticks)
		StopPolling();
		m_bRespawnPending = true;

		if (m_bDebugLogging)
			PrintFormat("[DXTR_Respawner] '%1' defeated; respawning in %2s", GetOwner().GetName(), m_fRespawnDelay, level: LogLevel.NORMAL);

		if (m_iRespawnDelayMs == 0)
			OnRespawnTimer();
		else
			GetGame().GetCallqueue().CallLater(OnRespawnTimer, m_iRespawnDelayMs, false);
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsWaveDefeated()
	{
		bool foundParticipating = false;
		int count = m_aSlots.Count();

		for (int i = 0; i < count; i++)
		{
			// Object slots only matter when the option is on
			if (!m_aIsAI[i] && !m_bRequireObjectsDestroyed)
				continue;

			SCR_ScenarioFrameworkSlotBase slot = m_aSlots[i];
			if (!slot)
				continue;

			bool terminated = slot.GetIsTerminated();

			// Ignore slots that were never selected/activated in this wave
			if (!terminated && !slot.GetIsInitiated())
				continue;

			foundParticipating = true;
			if (!terminated)
				return false;
		}

		return foundParticipating;
	}

	//------------------------------------------------------------------------------------------------
	// Timer callback: re-validates state after the delay, then respawns
	protected void OnRespawnTimer()
	{
		m_bRespawnPending = false;

		if (!CanRun() || !HasRespawnsLeft())
			return;

		// Wave may have been restored or changed during the delay
		if (!IsWaveDefeated())
		{
			StartPolling();
			return;
		}

		DoRespawn();
	}

	//------------------------------------------------------------------------------------------------
	// Performs the respawn. Callers must already have verified the wave is defeated.
	protected void DoRespawn()
	{
		m_iRespawnsUsed++;
		int restoredCount = 0;
		int count = m_aSlots.Count();

		for (int i = 0; i < count; i++)
		{
			if (!m_aIsAI[i] && !m_bRestoreDestroyedObjects)
				continue;

			SCR_ScenarioFrameworkSlotBase slot = m_aSlots[i];
			if (slot && slot.GetIsTerminated())
			{
				slot.RestoreToDefault(false, true, true, true);
				restoredCount++;
			}
		}

		if (m_bDebugLogging)
			PrintFormat("[DXTR_Respawner] '%1' spawned wave %2 (%3 slot(s) restored)", GetOwner().GetName(), m_iRespawnsUsed, restoredCount, level: LogLevel.NORMAL);

		// Resume polling only if more respawns remain
		if (HasRespawnsLeft())
			StartPolling();
	}

	//------------------------------------------------------------------------------------------------
	// Public API for Triggers & External Scripts
	//------------------------------------------------------------------------------------------------
	void StartRespawning()
	{
		m_bEnabled = true;
		m_bPaused = false;
		if (!m_bRespawnPending)
			StartPolling();
	}

	void StopRespawning()
	{
		m_bEnabled = false;
		m_bPaused = false;
		StopPolling();
		CancelPendingRespawn();
	}

	void PauseRespawning()
	{
		m_bPaused = true;
		StopPolling();
		CancelPendingRespawn();
	}

	void ResumeRespawning()
	{
		if (m_bEnabled && m_bPaused)
		{
			m_bPaused = false;
			if (!m_bRespawnPending)
				StartPolling();
		}
	}

	void RespawnNow()
	{
		if (!CanRun() || !HasRespawnsLeft() || !IsWaveDefeated())
			return;

		StopPolling();
		CancelPendingRespawn();
		DoRespawn();
	}

	void ResetRespawnCount()
	{
		m_iRespawnsUsed = 0;
		if (CanRun() && !m_bRespawnPending)
			StartPolling();
	}

	protected void CancelPendingRespawn()
	{
		if (m_bRespawnPending)
		{
			GetGame().GetCallqueue().Remove(OnRespawnTimer);
			m_bRespawnPending = false;
		}
	}

	//------------------------------------------------------------------------------------------------
	void ~DXTR_ScenarioRespawnerComponent()
	{
		// GetGame() can be null during shutdown
		ArmaReforgerScripted game = GetGame();
		if (!game)
			return;

		ScriptCallQueue queue = game.GetCallqueue();
		if (!queue)
			return;

		queue.Remove(InitializeRespawner);
		queue.Remove(CheckForDefeatedWave);
		queue.Remove(OnRespawnTimer);
	}
}