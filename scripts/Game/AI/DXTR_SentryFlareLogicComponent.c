[ComponentEditorProps(category: "DXTR/AI", description: "Fires an illumination flare overhead and dispatches nearby friendly groups when AI spots specified enemy factions.")]
class DXTR_SentryFlareLogicComponentClass : ScriptComponentClass
{
}

class DXTR_SentryFlareLogicComponent : ScriptComponent
{
	[Attribute("USSR,US", UIWidgets.EditBox, "Comma-separated Faction Keys that trigger the flare (e.g., USSR,US,FIA)")]
	protected string m_sTargetFactions;

	[Attribute("{4DF62982D8A52DB8}Prefabs/Weapons/Ammo/FlareEffect_30mm_RSP30_Red.et", UIWidgets.ResourceNamePicker, "Flare projectile/light prefab to spawn", "et")]
	protected ResourceName m_sFlarePrefab;

	[Attribute("50", UIWidgets.EditBox, "Height (meters) above sentry origin to spawn the flare")]
	protected float m_fFlareHeight;

	[Attribute("300", UIWidgets.EditBox, "Radius (meters) to alert nearby friendly AI groups")]
	protected float m_fAlertRadius;

	[Attribute("false", UIWidgets.CheckBox, "If true, flare fires only once per mission. If false, resets when threat clears.")]
	protected bool m_bSingleUseOnly;

	[Attribute("true", UIWidgets.CheckBox, "Enable verbose script console debug logging")]
	protected bool m_bDebugMode;

	protected bool m_bHasFiredFlare = false;
	protected bool m_bInitialized = false;
	protected float m_fInitTimer = 0.0;
	protected ref array<string> m_aParsedFactions = new array<string>();
	protected PerceptionComponent m_PerceptionComp;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		
		if (!m_sTargetFactions.IsEmpty())
		{
			m_sTargetFactions.Split(",", m_aParsedFactions, true);
		}
		
		SetEventMask(owner, EntityEvent.INIT | EntityEvent.FRAME);
		
		if (m_bDebugMode)
			Print(string.Format("[DXTR_Debug] Sentry Flare Component initialized on %1", owner.GetName()), LogLevel.NORMAL);
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!m_bInitialized)
		{
			m_fInitTimer += timeSlice;
			if (m_fInitTimer < 2.0)
				return;

			FindPerceptionInHierarchy(owner);
			if (m_PerceptionComp)
			{
				m_bInitialized = true;
				if (m_bDebugMode)
					Print(string.Format("[DXTR_Debug] Successfully acquired PerceptionComponent for group: %1", owner.GetName()), LogLevel.NORMAL);
			}
			else
			{
				m_fInitTimer = 0.0;
				return;
			}
		}

		if (!m_PerceptionComp)
			return;

		array<BaseTarget> targets = {};
		m_PerceptionComp.GetTargetsList(targets, true);

		// --- COOLDOWN / RESET LOGIC ---
		// If a flare has been fired, check if the group is no longer alerted (no active targets)
		if (m_bHasFiredFlare)
		{
			if (m_bSingleUseOnly)
				return;

			bool hasValidTarget = false;
			foreach (BaseTarget t : targets)
			{
				if (t && t.GetTargetEntity())
				{
					hasValidTarget = true;
					break;
				}
			}

			// If no valid targets remain, reset the state so they can launch another flare if re-engaged
			if (!hasValidTarget)
			{
				m_bHasFiredFlare = false;
				if (m_bDebugMode)
					Print(string.Format("[DXTR_Debug] Threat cleared for %1. Sentry flare trigger reset.", owner.GetName()), LogLevel.NORMAL);
			}
			return;
		}

		// --- DETECT THREAT & FIRE FLARE ---
		foreach (BaseTarget target : targets)
		{
			if (!target)
				continue;

			IEntity targetEntity = target.GetTargetEntity();
			if (!targetEntity)
				continue;

			FactionAffiliationComponent factionComp = FactionAffiliationComponent.Cast(targetEntity.FindComponent(FactionAffiliationComponent));
			if (!factionComp)
				continue;

			Faction targetFaction = factionComp.GetAffiliatedFaction();
			if (!targetFaction)
				continue;

			string targetKey = targetFaction.GetFactionKey();

			if (m_aParsedFactions.Contains(targetKey))
			{
				if (m_bDebugMode)
					Print(string.Format("[DXTR_Debug] Hostile target detected! Faction: %1. Triggering flare...", targetKey), LogLevel.NORMAL);

				m_bHasFiredFlare = true;
				SpawnFlare(owner.GetOrigin());
				break;
			}
		}
	}

	protected void FindPerceptionInHierarchy(IEntity owner)
	{
		m_PerceptionComp = PerceptionComponent.Cast(owner.FindComponent(PerceptionComponent));
		if (m_PerceptionComp)
			return;

		SCR_AIGroup group = SCR_AIGroup.Cast(owner);
		if (group)
		{
			IEntity leader = group.GetLeaderEntity();
			if (leader)
			{
				m_PerceptionComp = PerceptionComponent.Cast(leader.FindComponent(PerceptionComponent));
				if (m_PerceptionComp)
					return;
			}

			array<AIAgent> agents = {};
			group.GetAgents(agents);
			foreach (AIAgent agent : agents)
			{
				if (!agent)
					continue;
				IEntity agentEnt = agent.GetControlledEntity();
				if (agentEnt)
				{
					m_PerceptionComp = PerceptionComponent.Cast(agentEnt.FindComponent(PerceptionComponent));
					if (m_PerceptionComp)
						return;
				}
			}
		}

		IEntity child = owner.GetChildren();
		while (child)
		{
			m_PerceptionComp = PerceptionComponent.Cast(child.FindComponent(PerceptionComponent));
			if (m_PerceptionComp)
				return;

			child = child.GetSibling();
		}
	}

	protected void SpawnFlare(vector origin)
	{
		if (m_sFlarePrefab.IsEmpty())
		{
			Print("[DXTR_Debug] ERROR: m_sFlarePrefab is EMPTY!", LogLevel.ERROR);
			return;
		}

		vector spawnPos = origin;
		spawnPos[1] = spawnPos[1] + m_fFlareHeight;

		EntitySpawnParams params = new EntitySpawnParams();
		params.Transform[3] = spawnPos;

		Resource res = Resource.Load(m_sFlarePrefab);
		if (!res.IsValid())
			return;

		IEntity flareEnt = GetGame().SpawnEntityPrefab(res, GetGame().GetWorld(), params);

		if (flareEnt)
		{
			if (m_bDebugMode)
				Print(string.Format("[DXTR_Debug] SUCCESS: Flare spawned at %1", spawnPos.ToString()), LogLevel.NORMAL);

			Physics phys = flareEnt.GetPhysics();
			if (phys)
			{
				vector flareVelocity = Vector(1.2, -1.5, 0.8);
				phys.SetVelocity(flareVelocity);
			}

			GetGame().GetCallqueue().CallLater(DeleteFlare, 25000, false, flareEnt);

			AlertNearbyGroups(origin, m_fAlertRadius);
		}
	}

	protected void DeleteFlare(IEntity flareEnt)
	{
		if (flareEnt)
		{
			if (m_bDebugMode)
				Print("[DXTR_Debug] Flare burned out. Deleting entity.", LogLevel.NORMAL);

			SCR_EntityHelper.DeleteEntityAndChildren(flareEnt);
		}
	}

	protected void AlertNearbyGroups(vector flareOrigin, float searchRadius)
	{
		IEntity sentryOwner = GetOwner();
		FactionAffiliationComponent sentryFactionComp;
		
		sentryFactionComp = FactionAffiliationComponent.Cast(sentryOwner.FindComponent(FactionAffiliationComponent));

		if (!sentryFactionComp)
		{
			SCR_AIGroup sentryGroup = SCR_AIGroup.Cast(sentryOwner);
			if (sentryGroup)
			{
				IEntity leader = sentryGroup.GetLeaderEntity();
				if (leader)
					sentryFactionComp = FactionAffiliationComponent.Cast(leader.FindComponent(FactionAffiliationComponent));
			}
		}

		if (!sentryFactionComp)
		{
			IEntity child = sentryOwner.GetChildren();
			while (child)
			{
				sentryFactionComp = FactionAffiliationComponent.Cast(child.FindComponent(FactionAffiliationComponent));
				if (sentryFactionComp)
					break;
				child = child.GetSibling();
			}
		}

		if (!sentryFactionComp)
		{
			if (m_bDebugMode) Print("[DXTR_Debug] QRF ERROR: Sentry faction component missing after deep search!", LogLevel.ERROR);
			return;
		}

		Faction sentryFaction = sentryFactionComp.GetAffiliatedFaction();
		if (!sentryFaction)
		{
			if (m_bDebugMode) Print("[DXTR_Debug] QRF ERROR: Affiliated faction is null!", LogLevel.ERROR);
			return;
		}

		vector targetPos = flareOrigin;
		targetPos[1] = GetGame().GetWorld().GetSurfaceY(targetPos[0], targetPos[2]);

		AIWorld aiWorld = GetGame().GetAIWorld();
		if (!aiWorld)
			return;

		array<AIAgent> outAgents = {};
		aiWorld.GetAIAgents(outAgents);

		if (m_bDebugMode)
			Print(string.Format("[DXTR_Debug] QRF: Scanning %1 total world AI agents for Faction '%2'...", outAgents.Count(), sentryFaction.GetFactionKey()), LogLevel.NORMAL);

		ref array<SCR_AIGroup> processedGroups = {};

		foreach (AIAgent agent : outAgents)
		{
			if (!agent)
				continue;

			SCR_AIGroup group = SCR_AIGroup.Cast(agent.GetParentGroup());
			if (!group || group == sentryOwner || processedGroups.Contains(group))
				continue;

			processedGroups.Insert(group);

			float dist = vector.Distance(group.GetOrigin(), targetPos);
			if (dist > searchRadius)
				continue;

			FactionAffiliationComponent groupFactionComp = FactionAffiliationComponent.Cast(group.FindComponent(FactionAffiliationComponent));
			if (!groupFactionComp)
			{
				IEntity gLeader = group.GetLeaderEntity();
				if (gLeader)
					groupFactionComp = FactionAffiliationComponent.Cast(gLeader.FindComponent(FactionAffiliationComponent));
			}

			if (!groupFactionComp || groupFactionComp.GetAffiliatedFaction() != sentryFaction)
				continue;

			EntitySpawnParams params = new EntitySpawnParams();
			params.Transform[3] = targetPos;

			Resource res = Resource.Load("{B3E7B8DC2BAB8ACC}Prefabs/AI/Waypoints/AIWaypoint_SearchAndDestroy.et");
			if (!res.IsValid())
			{
				Print("[DXTR_Debug] ERROR: Waypoint Prefab is Invalid!", LogLevel.ERROR);
				continue;
			}

			AIWaypoint wp = AIWaypoint.Cast(GetGame().SpawnEntityPrefab(res, GetGame().GetWorld(), params));
			if (wp)
			{
				wp.SetOrigin(targetPos);
				group.AddWaypoint(wp);

				if (m_bDebugMode)
					Print(string.Format("[DXTR_Debug] DISPATCH SUCCESS: Group %1 (%2m away) routed to flare!", group.GetName(), dist.ToString()), LogLevel.NORMAL);
			}
		}
	}
}