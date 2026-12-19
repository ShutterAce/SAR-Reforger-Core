[ComponentEditorProps(category: "DXTR/AI", description: "Fires an illumination flare overhead, dispatches nearby friendly groups, and reports launches to DXTR_CampaignProgressComponent.")]
class DXTR_SentryFlareLogicComponentClass : ScriptComponentClass
{
}

class DXTR_SentryFlareLogicComponent : ScriptComponent
{
	// Static event fired whenever any sentry launches a flare (Core stays mission-agnostic)
	protected static ref ScriptInvoker m_OnFlareLaunched;

	static ScriptInvoker GetOnFlareLaunched()
	{
		if (!m_OnFlareLaunched)
			m_OnFlareLaunched = new ScriptInvoker();
		return m_OnFlareLaunched;
	}

	// -----------------------
	[Attribute("USSR,US,FIA", UIWidgets.EditBox, "Comma-separated Faction Keys that trigger the flare (e.g., USSR,US,FIA)")]
	protected string m_sTargetFactions;

	[Attribute("{4DF62982D8A52DB8}Prefabs/Weapons/Ammo/FlareEffect_30mm_RSP30_Red.et", UIWidgets.ResourceNamePicker, "Flare projectile/light prefab to spawn", "et")]
	protected ResourceName m_sFlarePrefab;

	[Attribute("60", UIWidgets.EditBox, "Height (meters) above sentry origin to spawn the flare")]
	protected float m_fFlareHeight;

	[Attribute("2.2", UIWidgets.EditBox, "Downward fall speed (meters per second)")]
	protected float m_fFallSpeed;

	[Attribute("20", UIWidgets.EditBox, "Burnout lifetime (seconds) before flare deletes")]
	protected float m_fBurnDuration;

	[Attribute("300", UIWidgets.EditBox, "Radius (meters) to alert nearby friendly AI groups")]
	protected float m_fAlertRadius;

	[Attribute("false", UIWidgets.CheckBox, "If true, flare fires only once per mission. If false, resets when threat clears.")]
	protected bool m_bSingleUseOnly;

	[Attribute("0.5", UIWidgets.EditBox, "Scan interval in seconds (default 0.5s for performance)")]
	protected float m_fScanInterval;

	[Attribute("false", UIWidgets.CheckBox, "Enable verbose script console debug logging")]
	protected bool m_bDebugMode;

	protected bool m_bHasFiredFlare = false;
	protected bool m_bInitialized = false;
	protected float m_fInitTimer = 0.0;
	protected float m_fScanTimer = 0.0;

	// Active flare tracking for reliable descent & burnout
	protected IEntity m_ActiveFlare;
	protected float m_fFlareLifeTimer = 0.0;
	protected vector m_vWindDrift;

	protected ref array<string> m_aParsedFactions = new array<string>();
	protected ref array<BaseTarget> m_aTargets = new array<BaseTarget>();
	protected PerceptionComponent m_PerceptionComp;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		// Only execute AI perception and entity spawning on the server/authority
		if (!Replication.IsServer())
			return;

		if (!m_sTargetFactions.IsEmpty())
		{
			m_sTargetFactions.Split(",", m_aParsedFactions, true);
		}

		SetEventMask(owner, EntityEvent.INIT | EntityEvent.FRAME);

		if (m_bDebugMode)
			Print(string.Format("[DXTR_Flare] Sentry Flare Component initialized on %1", owner.GetName()), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		// --- 1. UPDATE ACTIVE FLARE DESCENT & BURNOUT ---
		if (m_ActiveFlare)
		{
			UpdateActiveFlare(timeSlice);
		}

		// --- 2. DELAYED PERCEPTION INITIALIZATION ---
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
					Print(string.Format("[DXTR_Flare] Successfully acquired PerceptionComponent for: %1", owner.GetName()), LogLevel.NORMAL);
			}
			else
			{
				m_fInitTimer = 0.0;
				return;
			}
		}

		if (!m_PerceptionComp)
			return;

		// --- 3. THROTTLED THREAT SCAN ---
		m_fScanTimer += timeSlice;
		if (m_fScanTimer < m_fScanInterval)
			return;

		m_fScanTimer = 0.0;

		m_aTargets.Clear();
		m_PerceptionComp.GetTargetsList(m_aTargets, true);

		// --- 4. COOLDOWN / RESET LOGIC ---
		if (m_bHasFiredFlare)
		{
			if (m_bSingleUseOnly)
				return;

			bool hasValidTarget = false;
			foreach (BaseTarget t : m_aTargets)
			{
				if (t && t.GetTargetEntity())
				{
					hasValidTarget = true;
					break;
				}
			}

			if (!hasValidTarget)
			{
				m_bHasFiredFlare = false;
				if (m_bDebugMode)
					Print(string.Format("[DXTR_Flare] Threat cleared for %1. Sentry flare trigger reset.", owner.GetName()), LogLevel.NORMAL);
			}
			return;
		}

		// --- 5. DETECT THREAT & FIRE FLARE ---
		foreach (BaseTarget target : m_aTargets)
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
					Print(string.Format("[DXTR_Flare] Hostile target detected! Faction: %1. Triggering flare...", targetKey), LogLevel.NORMAL);

				m_bHasFiredFlare = true;
				SpawnFlare(owner.GetOrigin());
				break;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateActiveFlare(float timeSlice)
	{
		if (!m_ActiveFlare)
			return;

		m_fFlareLifeTimer += timeSlice;

		vector currentPos = m_ActiveFlare.GetOrigin();
		float groundY = GetGame().GetWorld().GetSurfaceY(currentPos[0], currentPos[2]);

		if (m_fFlareLifeTimer >= m_fBurnDuration || currentPos[1] <= groundY + 0.2)
		{
			if (m_bDebugMode)
				Print("[DXTR_Flare] Flare burned out or hit ground. Deleting entity.", LogLevel.NORMAL);

			SCR_EntityHelper.DeleteEntityAndChildren(m_ActiveFlare);
			m_ActiveFlare = null;
			return;
		}

		vector nextPos = currentPos;
		nextPos[0] = nextPos[0] + (m_vWindDrift[0] * timeSlice);
		nextPos[1] = nextPos[1] - (m_fFallSpeed * timeSlice);
		nextPos[2] = nextPos[2] + (m_vWindDrift[2] * timeSlice);

		m_ActiveFlare.SetOrigin(nextPos);
	}

	//------------------------------------------------------------------------------------------------
	protected void SpawnFlare(vector origin)
	{
		if (m_sFlarePrefab.IsEmpty())
		{
			if (m_bDebugMode)
				Print("[DXTR_Flare] ERROR: m_sFlarePrefab is EMPTY!", LogLevel.ERROR);
			return;
		}

		if (m_ActiveFlare)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(m_ActiveFlare);
			m_ActiveFlare = null;
		}

		vector spawnPos = origin;
		spawnPos[1] = spawnPos[1] + m_fFlareHeight;

		EntitySpawnParams params = new EntitySpawnParams();
		params.Transform[3] = spawnPos;

		Resource res = Resource.Load(m_sFlarePrefab);
		if (!res.IsValid())
			return;

		m_ActiveFlare = GetGame().SpawnEntityPrefab(res, GetGame().GetWorld(), params);

		if (m_ActiveFlare)
		{
			m_fFlareLifeTimer = 0.0;
			m_vWindDrift = Vector(Math.RandomFloat(-0.6, 0.6), 0, Math.RandomFloat(-0.6, 0.6));

			if (m_bDebugMode)
				Print(string.Format("[DXTR_Flare] SUCCESS: Flare spawned at %1 (Falling at %2 m/s)", spawnPos.ToString(), m_fFallSpeed.ToString()), LogLevel.NORMAL);

		// Alert nearby friendly groups within search radius
			AlertNearbyGroups(origin, m_fAlertRadius);

		// Broadcast flare launch so dependent mods (e.g., Rattler) can react without coupling Core
			if (m_OnFlareLaunched)
				m_OnFlareLaunched.Invoke(1);
		}
	}

	//------------------------------------------------------------------------------------------------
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

	//------------------------------------------------------------------------------------------------
	protected void AlertNearbyGroups(vector flareOrigin, float searchRadius)
	{
		IEntity sentryOwner = GetOwner();
		FactionAffiliationComponent sentryFactionComp = FactionAffiliationComponent.Cast(sentryOwner.FindComponent(FactionAffiliationComponent));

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
			if (m_bDebugMode)
				Print("[DXTR_Flare] QRF ERROR: Sentry faction component missing after deep search!", LogLevel.ERROR);
			return;
		}

		Faction sentryFaction = sentryFactionComp.GetAffiliatedFaction();
		if (!sentryFaction)
		{
			if (m_bDebugMode)
				Print("[DXTR_Flare] QRF ERROR: Affiliated faction is null!", LogLevel.ERROR);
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
			Print(string.Format("[DXTR_Flare] QRF: Scanning %1 total world AI agents for Faction '%2'...", outAgents.Count(), sentryFaction.GetFactionKey()), LogLevel.NORMAL);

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
				Print("[DXTR_Flare] ERROR: Waypoint Prefab is Invalid!", LogLevel.ERROR);
				continue;
			}

			AIWaypoint wp = AIWaypoint.Cast(GetGame().SpawnEntityPrefab(res, GetGame().GetWorld(), params));
			if (wp)
			{
				wp.SetOrigin(targetPos);
				group.AddWaypoint(wp);

				if (m_bDebugMode)
					Print(string.Format("[DXTR_Flare] DISPATCH SUCCESS: Group %1 (%2m away) routed to flare!", group.GetName(), dist.ToString()), LogLevel.NORMAL);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (m_ActiveFlare)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(m_ActiveFlare);
			m_ActiveFlare = null;
		}
		super.OnDelete(owner);
	}
}