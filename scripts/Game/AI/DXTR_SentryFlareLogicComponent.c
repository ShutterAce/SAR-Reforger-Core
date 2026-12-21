[ComponentEditorProps(category: "DXTR/AI", description: "Fires an illumination flare overhead, dispatches nearby friendly groups to search along the bearing of the spotted target, and reports launches to DXTR_CampaignProgressComponent.")]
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

	[Attribute("300", UIWidgets.EditBox, "Radius (meters) around the sentry in which friendly AI groups are alerted")]
	protected float m_fAlertRadius;

	[Attribute("false", UIWidgets.CheckBox, "If true, flare fires only once per mission. If false, resets when threat clears.")]
	protected bool m_bSingleUseOnly;

	[Attribute("0.5", UIWidgets.EditBox, "Scan interval in seconds (default 0.5s for performance)")]
	protected float m_fScanInterval;

	[Attribute("0", UIWidgets.EditBox, "Seconds between repeat flares while the threat is still in view. 0 = one flare per contact (original behavior).")]
	protected float m_fRepeatInterval;

	// --- Responder waypoint settings ---
	[Attribute("{B3E7B8DC2BAB8ACC}Prefabs/AI/Waypoints/AIWaypoint_SearchAndDestroy.et", UIWidgets.ResourceNamePicker, "Search and Destroy waypoint prefab given to responding groups", "et")]
	protected ResourceName m_sSearchWaypointPrefab;

	[Attribute("true", UIWidgets.CheckBox, "Place the search waypoint along the bearing from the sentry to the spotted target. If false, responders go to the sentry's position (original behavior).")]
	protected bool m_bSearchAlongBearing;

	[Attribute("100", UIWidgets.EditBox, "Minimum distance (meters) from the sentry along the bearing")]
	protected float m_fBearingMinDistance;

	[Attribute("300", UIWidgets.EditBox, "Maximum distance (meters) from the sentry along the bearing")]
	protected float m_fBearingMaxDistance;

	[Attribute("12", UIWidgets.EditBox, "Random angular error (+/- degrees) applied to the bearing")]
	protected float m_fBearingJitterDegrees;

	[Attribute("150", UIWidgets.EditBox, "Completion radius (meters) of the search waypoint. 0 = leave the prefab default.")]
	protected float m_fSearchRadius;

	[Attribute("0", UIWidgets.EditBox, "Seconds after an alert before responder waypoints are removed. 0 = remove only when the threat clears or the sentry dies.")]
	protected float m_fWaypointLifetime;

	[Attribute("false", UIWidgets.CheckBox, "If true, the sentry goes blind for good when the member carrying its perception dies or is removed (killing that member disables the flare). If false, it keeps watching through a surviving member.")]
	protected bool m_bLeaderLossBlindsSentry;

	[Attribute("false", UIWidgets.CheckBox, "Enable verbose script console debug logging")]
	protected bool m_bDebugMode;

	// Agents farther than (alert radius + this) from the sentry are skipped before their group is looked up
	protected const float AGENT_PREFILTER_MARGIN = 75.0;

	protected bool m_bHasFiredFlare = false;
	protected float m_fLastLaunchTime = 0.0;

	// Active flare tracking for reliable descent & burnout (frame event is only enabled while a flare exists)
	protected IEntity m_ActiveFlare;
	protected float m_fFlareLifeTimer = 0.0;
	protected vector m_vWindDrift;

	protected ref array<string> m_aParsedFactions = new array<string>();
	protected ref array<BaseTarget> m_aTargets = new array<BaseTarget>();
	protected ref array<AIAgent> m_aAgentsCache = new array<AIAgent>();
	protected ref array<AIWaypoint> m_aResponderWaypoints = new array<AIWaypoint>();
	protected PerceptionComponent m_PerceptionComp;
	protected IEntity m_PerceptionOwner;     // entity carrying m_PerceptionComp (weak: becomes null when deleted)
	protected Faction m_SentryFaction;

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
			for (int i = 0; i < m_aParsedFactions.Count(); i++)
				m_aParsedFactions[i] = m_aParsedFactions[i].Trim();
		}

		// Give the group time to fill with members before looking for a perception component
		GetGame().GetCallqueue().CallLater(TryAcquirePerception, 2000, false);

		if (m_bDebugMode)
			Print(string.Format("[DXTR_Flare] Sentry Flare Component initialized on %1", owner.GetName()), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	// Retries every 2 seconds until a perception component exists, then starts the throttled scan loop
	protected void TryAcquirePerception()
	{
		FindPerceptionInHierarchy(GetOwner());
		if (!m_PerceptionComp)
		{
			GetGame().GetCallqueue().CallLater(TryAcquirePerception, 2000, false);
			return;
		}

		if (m_bDebugMode)
			Print(string.Format("[DXTR_Flare] Successfully acquired PerceptionComponent for: %1", GetOwner().GetName()), LogLevel.NORMAL);

		// Random stagger so sentries spawned together do not all scan on the same tick
		int intervalMs = Math.Max(100, (int)(m_fScanInterval * 1000));
		GetGame().GetCallqueue().CallLater(StartScanLoop, Math.RandomInt(0, intervalMs), false);
	}

	//------------------------------------------------------------------------------------------------
	protected void StartScanLoop()
	{
		int intervalMs = Math.Max(100, (int)(m_fScanInterval * 1000));
		GetGame().GetCallqueue().CallLater(ScanForThreats, intervalMs, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void StopScanLoop()
	{
		GetGame().GetCallqueue().Remove(ScanForThreats);
	}

	//------------------------------------------------------------------------------------------------
	protected void ScanForThreats()
	{
		// A sentry group with no members left has nothing to scan with
		if (!IsSentryAlive())
		{
			if (m_bDebugMode)
				Print(string.Format("[DXTR_Flare] Sentry %1 has no members left. Stopping scan and clearing responders.", GetOwner().GetName()), LogLevel.NORMAL);

			StopScanLoop();
			ClearResponderWaypoints();
			return;
		}

		// The perception component lives on a member of the group. If that member was deleted (garbage collection,
		// despawn) or has died, look for one on a surviving member instead of scanning through a dead pointer.
		if (!m_PerceptionComp || !IsPerceptionOwnerAlive())
		{
			// Optional behavior: losing the member that carries the perception disables the sentry for good
			if (m_bLeaderLossBlindsSentry)
			{
				if (m_bDebugMode)
					Print(string.Format("[DXTR_Flare] Perception owner lost for %1. Sentry is blind.", GetOwner().GetName()), LogLevel.NORMAL);

				m_PerceptionComp = null;
				StopScanLoop();
				ClearResponderWaypoints();
				return;
			}

			m_PerceptionComp = null;
			FindPerceptionInHierarchy(GetOwner());

			if (!m_PerceptionComp || !IsPerceptionOwnerAlive())
				return;

			if (m_bDebugMode)
				Print(string.Format("[DXTR_Flare] Reacquired PerceptionComponent for: %1", GetOwner().GetName()), LogLevel.NORMAL);
		}

		m_aTargets.Clear();
		m_PerceptionComp.GetTargetsList(m_aTargets, true);

		// --- COOLDOWN / RESET / REPEAT LOGIC ---
		if (m_bHasFiredFlare)
		{
			// Single-use sentries never need to scan again
			if (m_bSingleUseOnly)
			{
				StopScanLoop();
				return;
			}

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

				// Alert is over: responders drop the search order and resume their own waypoints
				ClearResponderWaypoints();

				if (m_bDebugMode)
					Print(string.Format("[DXTR_Flare] Threat cleared for %1. Sentry flare trigger reset.", GetOwner().GetName()), LogLevel.NORMAL);
				return;
			}

			// Optional repeat launch while the threat is still in view
			if (m_fRepeatInterval > 0)
			{
				float now = GetGame().GetWorld().GetWorldTime();
				if ((now - m_fLastLaunchTime) >= (m_fRepeatInterval * 1000))
				{
					IEntity repeatTarget = FindHostileTarget();
					if (repeatTarget)
						TriggerAlert(repeatTarget);
				}
			}
			return;
		}

		// --- DETECT THREAT & FIRE FLARE ---
		IEntity hostile = FindHostileTarget();
		if (hostile)
		{
			if (m_bDebugMode)
				Print(string.Format("[DXTR_Flare] Hostile target detected by %1. Triggering flare...", GetOwner().GetName()), LogLevel.NORMAL);

			TriggerAlert(hostile);
		}
	}

	//------------------------------------------------------------------------------------------------
	// Returns the first perceived entity whose faction key is on the trigger list
	protected IEntity FindHostileTarget()
	{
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

			if (m_aParsedFactions.Contains(targetFaction.GetFactionKey()))
			{
				if (m_bDebugMode)
					Print(string.Format("[DXTR_Flare] Hostile faction: %1", targetFaction.GetFactionKey()), LogLevel.NORMAL);

				return targetEntity;
			}
		}

		return null;
	}

	//------------------------------------------------------------------------------------------------
	// False when the character carrying the perception component is dead or gone
	protected bool IsPerceptionOwnerAlive()
	{
		IEntity perceptionOwner = m_PerceptionOwner;
		if (!perceptionOwner)
			return false;

		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(perceptionOwner.FindComponent(SCR_CharacterControllerComponent));
		if (!controller)
			return true;

		return (controller.GetLifeState() == ECharacterLifeState.ALIVE);
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsSentryAlive()
	{
		SCR_AIGroup group = SCR_AIGroup.Cast(GetOwner());
		if (!group)
			return true;

		m_aAgentsCache.Clear();
		group.GetAgents(m_aAgentsCache);
		return m_aAgentsCache.Count() > 0;
	}

	//------------------------------------------------------------------------------------------------
	protected void TriggerAlert(IEntity targetEntity)
	{
		m_bHasFiredFlare = true;
		m_fLastLaunchTime = GetGame().GetWorld().GetWorldTime();

		vector sentryPos = GetOwner().GetOrigin();

		if (!SpawnFlare(sentryPos))
			return;

		// Alert nearby friendly groups and point them along the bearing of the target
		vector searchPos = ComputeSearchPosition(sentryPos, targetEntity);
		AlertNearbyGroups(sentryPos, m_fAlertRadius, searchPos);

		// Broadcast flare launch so dependent mods (e.g., Rattler) can react without coupling Core
		if (m_OnFlareLaunched)
			m_OnFlareLaunched.Invoke(1);
	}

	//------------------------------------------------------------------------------------------------
	// Picks a point along the sentry-to-target bearing, with random distance and angular error.
	// Falls back to the sentry's own position when bearing mode is off or the target is on top of the sentry.
	protected vector ComputeSearchPosition(vector sentryPos, IEntity targetEntity)
	{
		vector result = sentryPos;

		if (m_bSearchAlongBearing && targetEntity)
		{
			vector toTarget = targetEntity.GetOrigin() - sentryPos;
			float flatSq = (toTarget[0] * toTarget[0]) + (toTarget[2] * toTarget[2]);

			if (flatSq > 1.0)
			{
				// Bearing measured from +Z, matching Sin for X and Cos for Z below
				float yaw = Math.Atan2(toTarget[0], toTarget[2]);
				yaw += Math.RandomFloat(-m_fBearingJitterDegrees, m_fBearingJitterDegrees) * Math.DEG2RAD;

				float dist = Math.RandomFloat(m_fBearingMinDistance, m_fBearingMaxDistance);
				result[0] = sentryPos[0] + (Math.Sin(yaw) * dist);
				result[2] = sentryPos[2] + (Math.Cos(yaw) * dist);
			}
		}

		result[1] = GetGame().GetWorld().GetSurfaceY(result[0], result[2]);
		return result;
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
			ClearEventMask(GetOwner(), EntityEvent.FRAME);
			return;
		}

		vector nextPos = currentPos;
		nextPos[0] = nextPos[0] + (m_vWindDrift[0] * timeSlice);
		nextPos[1] = nextPos[1] - (m_fFallSpeed * timeSlice);
		nextPos[2] = nextPos[2] + (m_vWindDrift[2] * timeSlice);

		m_ActiveFlare.SetOrigin(nextPos);
	}

	//------------------------------------------------------------------------------------------------
	// Frame event is only enabled while a flare is falling
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!m_ActiveFlare)
		{
			ClearEventMask(owner, EntityEvent.FRAME);
			return;
		}

		UpdateActiveFlare(timeSlice);
	}

	//------------------------------------------------------------------------------------------------
	protected bool SpawnFlare(vector origin)
	{
		if (m_sFlarePrefab.IsEmpty())
		{
			if (m_bDebugMode)
				Print("[DXTR_Flare] ERROR: m_sFlarePrefab is EMPTY!", LogLevel.ERROR);
			return false;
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
			return false;

		m_ActiveFlare = GetGame().SpawnEntityPrefab(res, GetGame().GetWorld(), params);
		if (!m_ActiveFlare)
			return false;

		m_fFlareLifeTimer = 0.0;
		m_vWindDrift = Vector(Math.RandomFloat(-0.6, 0.6), 0, Math.RandomFloat(-0.6, 0.6));

		// Start per-frame descent updates for this flare only
		SetEventMask(GetOwner(), EntityEvent.FRAME);

		if (m_bDebugMode)
			Print(string.Format("[DXTR_Flare] SUCCESS: Flare spawned at %1 (Falling at %2 m/s)", spawnPos.ToString(), m_fFallSpeed.ToString()), LogLevel.NORMAL);

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected bool TryPerceptionFrom(IEntity ent)
	{
		if (!ent)
			return false;

		PerceptionComponent comp = PerceptionComponent.Cast(ent.FindComponent(PerceptionComponent));
		if (!comp)
			return false;

		m_PerceptionComp = comp;
		m_PerceptionOwner = ent;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void FindPerceptionInHierarchy(IEntity owner)
	{
		m_PerceptionComp = null;
		m_PerceptionOwner = null;

		if (TryPerceptionFrom(owner))
			return;

		SCR_AIGroup group = SCR_AIGroup.Cast(owner);
		if (group)
		{
			if (TryPerceptionFrom(group.GetLeaderEntity()))
				return;

			array<AIAgent> agents = {};
			group.GetAgents(agents);
			foreach (AIAgent agent : agents)
			{
				if (agent && TryPerceptionFrom(agent.GetControlledEntity()))
					return;
			}
		}

		IEntity child = owner.GetChildren();
		while (child)
		{
			if (TryPerceptionFrom(child))
				return;

			child = child.GetSibling();
		}
	}

	//------------------------------------------------------------------------------------------------
	// Resolves the sentry's faction once and caches it
	protected Faction GetSentryFaction()
	{
		if (m_SentryFaction)
			return m_SentryFaction;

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
			return null;
		}

		m_SentryFaction = sentryFactionComp.GetAffiliatedFaction();
		if (!m_SentryFaction && m_bDebugMode)
			Print("[DXTR_Flare] QRF ERROR: Affiliated faction is null!", LogLevel.ERROR);

		return m_SentryFaction;
	}

	//------------------------------------------------------------------------------------------------
	// Alerts friendly groups within searchRadius of the sentry and gives each a Search & Destroy waypoint at searchPos.
	// The waypoint goes to the FRONT of each group's queue so it runs before a cycling patrol, and is removed
	// again when the alert ends so the group falls back to its own route.
	protected void AlertNearbyGroups(vector sentryPos, float searchRadius, vector searchPos)
	{
		Faction sentryFaction = GetSentryFaction();
		if (!sentryFaction)
			return;

		AIWorld aiWorld = GetGame().GetAIWorld();
		if (!aiWorld)
			return;

		Resource wpRes = Resource.Load(m_sSearchWaypointPrefab);
		if (!wpRes.IsValid())
		{
			Print("[DXTR_Flare] ERROR: Waypoint Prefab is Invalid!", LogLevel.ERROR);
			return;
		}

		vector groundPos = sentryPos;
		groundPos[1] = GetGame().GetWorld().GetSurfaceY(groundPos[0], groundPos[2]);

		float prefilterRadius = searchRadius + AGENT_PREFILTER_MARGIN;
		float prefilterSq = prefilterRadius * prefilterRadius;

		array<AIAgent> outAgents = {};
		aiWorld.GetAIAgents(outAgents);

		if (m_bDebugMode)
			Print(string.Format("[DXTR_Flare] QRF: Scanning %1 total world AI agents for Faction '%2'...", outAgents.Count(), sentryFaction.GetFactionKey()), LogLevel.NORMAL);

		IEntity sentryOwner = GetOwner();
		ref array<SCR_AIGroup> processedGroups = {};

		foreach (AIAgent agent : outAgents)
		{
			if (!agent)
				continue;

			// Cheap distance check on the agent before looking up its group
			IEntity agentEnt = agent.GetControlledEntity();
			if (!agentEnt || vector.DistanceSq(agentEnt.GetOrigin(), groundPos) > prefilterSq)
				continue;

			SCR_AIGroup group = SCR_AIGroup.Cast(agent.GetParentGroup());
			if (!group || group == sentryOwner || processedGroups.Contains(group))
				continue;

			processedGroups.Insert(group);

			float dist = vector.Distance(group.GetOrigin(), groundPos);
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

			AIWaypoint wp = SpawnSearchWaypoint(wpRes, searchPos);
			if (!wp)
				continue;

			group.AddWaypointAt(wp, 0);
			m_aResponderWaypoints.Insert(wp);

			if (m_bDebugMode)
				Print(string.Format("[DXTR_Flare] DISPATCH SUCCESS: Group %1 (%2m away) routed to search point %3", group.GetName(), dist.ToString(), searchPos.ToString()), LogLevel.NORMAL);
		}

		// Optional hard expiry for this alert's waypoints
		if (m_fWaypointLifetime > 0 && !m_aResponderWaypoints.IsEmpty())
		{
			GetGame().GetCallqueue().Remove(ClearResponderWaypoints);
			GetGame().GetCallqueue().CallLater(ClearResponderWaypoints, m_fWaypointLifetime * 1000, false);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected AIWaypoint SpawnSearchWaypoint(Resource wpRes, vector pos)
	{
		EntitySpawnParams params = new EntitySpawnParams();
		params.Transform[3] = pos;

		AIWaypoint wp = AIWaypoint.Cast(GetGame().SpawnEntityPrefab(wpRes, GetGame().GetWorld(), params));
		if (!wp)
			return null;

		wp.SetOrigin(pos);

		// Large radius lets each group choose its own search points instead of stacking on one spot
		if (m_fSearchRadius > 0)
			wp.SetCompletionRadius(m_fSearchRadius);

		return wp;
	}

	//------------------------------------------------------------------------------------------------
	// Removes every search waypoint this sentry handed out that is still alive.
	// Groups drop the order and continue with the rest of their queue (their normal route).
	protected void ClearResponderWaypoints()
	{
		GetGame().GetCallqueue().Remove(ClearResponderWaypoints);

		foreach (AIWaypoint wp : m_aResponderWaypoints)
		{
			if (wp)
				SCR_EntityHelper.DeleteEntityAndChildren(wp);
		}

		m_aResponderWaypoints.Clear();
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(TryAcquirePerception);
		GetGame().GetCallqueue().Remove(StartScanLoop);
		GetGame().GetCallqueue().Remove(ScanForThreats);

		ClearResponderWaypoints();

		if (m_ActiveFlare)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(m_ActiveFlare);
			m_ActiveFlare = null;
		}
		super.OnDelete(owner);
	}
}