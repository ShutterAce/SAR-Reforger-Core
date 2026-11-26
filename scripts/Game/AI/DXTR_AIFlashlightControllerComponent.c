[ComponentEditorProps(category: "DXTR/AI", description: "Standalone controller to manage AI flashlight states across groups or factions.")]
class DXTR_AIFlashlightControllerComponentClass : ScriptComponentClass
{
}

class DXTR_AIFlashlightControllerComponent : ScriptComponent
{
	[Attribute("true", UIWidgets.CheckBox, "Force disable flashlights globally on spawn for specified factions")]
	protected bool m_bDisableOnStart;

	[Attribute("USSR,FIA,US", UIWidgets.EditBox, "Comma-separated target factions to enforce flashlight rules on")]
	protected string m_sTargetFactions;

	[Attribute("true", UIWidgets.CheckBox, "If true, completely removes flashlight item from AI inventory to prevent AI behavior tree from re-enabling it.")]
	protected bool m_bRemoveItemFromInventory;

	[Attribute("true", UIWidgets.CheckBox, "Enable console debug print outputs")]
	protected bool m_bDebugMode;

	protected ref array<string> m_aParsedFactions = new array<string>();
	protected float m_fTimer = 0;
	protected bool m_bHasRunFirstPass = false;
	protected bool m_bHasRunSecondPass = false;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (!m_sTargetFactions.IsEmpty())
			m_sTargetFactions.Split(",", m_aParsedFactions, true);

		SetEventMask(owner, EntityEvent.FRAME);

		if (m_bDebugMode)
			Print(string.Format("[DXTR_Flashlight] Controller Initialized on %1. Factions: %2", owner.GetName(), m_sTargetFactions), LogLevel.NORMAL);
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!m_bDisableOnStart || m_bHasRunSecondPass)
			return;

		m_fTimer += timeSlice;

		if (!m_bHasRunFirstPass && m_fTimer >= 4.0)
		{
			m_bHasRunFirstPass = true;
			ExecuteFlashlightSuppression();
		}

		if (m_fTimer >= 10.0)
		{
			m_bHasRunSecondPass = true;
			ExecuteFlashlightSuppression();
		}
	}

	protected void ExecuteFlashlightSuppression()
	{
		if (m_bDebugMode)
			Print(string.Format("[DXTR_Flashlight] Running suppression pass at t=%1s...", m_fTimer.ToString()), LogLevel.NORMAL);

		foreach (string factionKey : m_aParsedFactions)
		{
			SetFactionFlashlights(factionKey);
		}
	}

	//! Disables or strips light sources on a character entity
	protected void DisableCharacterFlashlight(IEntity charEnt, bool bDebug)
	{
		if (!charEnt)
			return;

		// 1. Put away active held gadget
		SCR_GadgetManagerComponent gadgetMgr = SCR_GadgetManagerComponent.Cast(charEnt.FindComponent(SCR_GadgetManagerComponent));
		if (gadgetMgr)
		{
			gadgetMgr.RemoveHeldGadget();
		}

		// 2. Scan Inventory for Flashlight Item
		SCR_InventoryStorageManagerComponent invMgr = SCR_InventoryStorageManagerComponent.Cast(charEnt.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!invMgr)
			return;

		array<IEntity> items = new array<IEntity>();
		invMgr.GetItems(items);

		foreach (IEntity item : items)
		{
			if (!item)
				continue;

			SCR_GadgetComponent gadget = SCR_GadgetComponent.Cast(item.FindComponent(SCR_GadgetComponent));
			if (gadget && gadget.GetType() == EGadgetType.FLASHLIGHT)
			{
				if (m_bRemoveItemFromInventory)
				{
					// Physically delete the flashlight item from AI inventory
					invMgr.TryDeleteItem(item);
					if (bDebug)
						Print(string.Format("[DXTR_Flashlight] Stripped flashlight item from unit: %1", charEnt.GetName()), LogLevel.NORMAL);
				}
				else
				{
					// Turn off the gadget mode
					gadget.ToggleFocused(false);
					if (bDebug)
						Print(string.Format("[DXTR_Flashlight] Toggled off flashlight mode on unit: %1", charEnt.GetName()), LogLevel.NORMAL);
				}
			}
		}
	}

	//! Toggle/Disable flashlights globally across all AI matching a faction key
	void SetFactionFlashlights(string factionKey)
	{
		AIWorld aiWorld = GetGame().GetAIWorld();
		if (!aiWorld)
		{
			Print("[DXTR_Flashlight] ERROR: AIWorld not found!", LogLevel.ERROR);
			return;
		}

		array<AIAgent> outAgents = {};
		aiWorld.GetAIAgents(outAgents);

		int processedCount = 0;

		foreach (AIAgent agent : outAgents)
		{
			if (!agent)
				continue;

			IEntity charEnt = agent.GetControlledEntity();
			if (!charEnt)
				continue;

			FactionAffiliationComponent factionComp = FactionAffiliationComponent.Cast(charEnt.FindComponent(FactionAffiliationComponent));
			if (factionComp && factionComp.GetAffiliatedFaction())
			{
				if (factionComp.GetAffiliatedFaction().GetFactionKey() == factionKey)
				{
					DisableCharacterFlashlight(charEnt, true);
					processedCount++;
				}
			}
		}

		Print(string.Format("[DXTR_Flashlight] Faction '%1' pass completed. Processed %2 AI agents.", factionKey, processedCount), LogLevel.NORMAL);
	}
}