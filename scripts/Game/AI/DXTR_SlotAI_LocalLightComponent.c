[ComponentEditorProps(category: "DXTR/ScenarioFramework", description: "Activates local lights and gadgets permanently for entities spawned by this SlotAI.")]
class DXTR_SlotAI_LocalLightComponentClass : ScriptComponentClass
{
}

class DXTR_SlotAI_LocalLightComponent : ScriptComponent
{
	[Attribute("1.5", UIWidgets.EditBox, "Delay in seconds after spawn before forcing flashlight on")]
	protected float m_fSpawnDelay;

	[Attribute("true", UIWidgets.CheckBox, "Continuously force flashlight ON every 2 seconds (prevents AI BT from turning it off)")]
	protected bool m_bForceLoop;

	[Attribute("false", UIWidgets.CheckBox, "Run only on the server. Saves client CPU, but turn it on only after confirming the lights still show for clients.")]
	protected bool m_bServerOnly;

	protected SCR_ScenarioFrameworkSlotAI m_SlotAI;
	protected bool m_bInitialized = false;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (m_bServerOnly && !Replication.IsServer())
			return;

		m_SlotAI = SCR_ScenarioFrameworkSlotAI.Cast(owner.FindComponent(SCR_ScenarioFrameworkSlotAI));

		// Periodically poll for spawned entities so we don't rely on specific invoker names
		GetGame().GetCallqueue().CallLater(CheckAndTurnOnFlashlights, 1000, true);
	}

	protected void CheckAndTurnOnFlashlights()
	{
		IEntity spawnedEnt = GetOwner();
		if (m_SlotAI)
		{
			spawnedEnt = m_SlotAI.GetSpawnedEntity();
		}

		if (!spawnedEnt)
			return;

		// Once the entity is found, apply flashlight logic
		TurnOnSlotFlashlights(spawnedEnt);

		// If loop isn't enabled, remove the repeating callqueue check after first successful pass
		if (!m_bForceLoop)
		{
			GetGame().GetCallqueue().Remove(CheckAndTurnOnFlashlights);
		}
	}

	protected void TurnOnSlotFlashlights(IEntity spawnedEnt)
	{
		// Handle AI Group
		SCR_AIGroup aiGroup = SCR_AIGroup.Cast(spawnedEnt);
		if (aiGroup)
		{
			array<AIAgent> agents = {};
			aiGroup.GetAgents(agents);

			foreach (AIAgent agent : agents)
			{
				if (!agent)
					continue;

				IEntity charEnt = agent.GetControlledEntity();
				if (charEnt)
				{
					EnableCharacterFlashlight(charEnt);
				}
			}
		}
		else
		{
			// Direct Character Entity
			EnableCharacterFlashlight(spawnedEnt);
		}
	}

	protected void EnableCharacterFlashlight(IEntity charEnt)
	{
		if (!charEnt)
			return;

		SCR_GadgetManagerComponent gadgetMgr = SCR_GadgetManagerComponent.Cast(charEnt.FindComponent(SCR_GadgetManagerComponent));
		if (!gadgetMgr)
			return;

		IEntity flashlightEnt = gadgetMgr.GetHeldGadget();
		if (!flashlightEnt)
		{
			flashlightEnt = gadgetMgr.GetGadgetByType(EGadgetType.FLASHLIGHT);
		}

		if (flashlightEnt)
		{
			SCR_GadgetComponent gadget = SCR_GadgetComponent.Cast(flashlightEnt.FindComponent(SCR_GadgetComponent));
			if (gadget)
			{
				// In vanilla Reforger, ToggleFocused(true) forces the active beam light ON
				gadget.ToggleFocused(true);
			}
		}
	}

	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(CheckAndTurnOnFlashlights);
		super.OnDelete(owner);
	}
}