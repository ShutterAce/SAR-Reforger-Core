[ComponentEditorProps(category: "DXTR/Core", description: "Universally alerts nearby AI groups to investigate when any vehicle is destroyed (e.g., C4/explosions with no visible shooter).")]
class DXTR_ExplosionAlertComponentClass : SCR_BaseGameModeComponentClass
{
}

class DXTR_ExplosionAlertComponent : SCR_BaseGameModeComponent
{
	[Attribute("100", UIWidgets.EditBox, "Radius (meters) within which AI groups investigate a destroyed vehicle")]
	protected float m_fAlertRadius;

	[Attribute("true", UIWidgets.CheckBox, "Only alert groups belonging to the destroyed vehicle's faction (if false, any nearby AI investigates)")]
	protected bool m_bMatchVehicleFaction;

	[Attribute("{B3E7B8DC2BAB8ACC}Prefabs/AI/Waypoints/AIWaypoint_SearchAndDestroy.et", UIWidgets.ResourceNamePicker, "Search and Destroy waypoint prefab given to alerted groups", "et")]
	protected ResourceName m_sSearchWaypointPrefab;

	[Attribute("true", UIWidgets.CheckBox, "Enable console debug logging")]
	protected bool m_bDebugMode;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (RplSession.Mode() == RplMode.Client)
			return;

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
			gameMode.GetOnControllableDestroyed().Insert(OnControllableDestroyedHandler);
	}

	//------------------------------------------------------------------------------------------------
	void ~DXTR_ExplosionAlertComponent()
	{
		if (!GetGame())
			return;

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
			gameMode.GetOnControllableDestroyed().Remove(OnControllableDestroyedHandler);
	}

	//------------------------------------------------------------------------------------------------
	//------------------------------------------------------------------------------------------------
	protected void OnControllableDestroyedHandler(notnull SCR_InstigatorContextData instigatorContextData)
	{
		IEntity entity = instigatorContextData.GetVictimEntity();
		if (!entity)
			return;

		// Filter to vehicles only (ignores individual infantry deaths)
		if (!Vehicle.Cast(entity))
			return;

		Faction targetFaction = null;
		if (m_bMatchVehicleFaction)
		{
			FactionAffiliationComponent fComp = FactionAffiliationComponent.Cast(entity.FindComponent(FactionAffiliationComponent));
			if (fComp)
				targetFaction = fComp.GetAffiliatedFaction();
		}

		AlertNearbyGroups(entity.GetOrigin(), m_fAlertRadius, targetFaction);
	}
	
	//------------------------------------------------------------------------------------------------
	protected void AlertNearbyGroups(vector origin, float searchRadius, Faction requiredFaction)
	{
		AIWorld aiWorld = GetGame().GetAIWorld();
		if (!aiWorld)
			return;

		vector targetPos = origin;
		targetPos[1] = GetGame().GetWorld().GetSurfaceY(targetPos[0], targetPos[2]);

		Resource res = Resource.Load(m_sSearchWaypointPrefab);
		if (!res.IsValid())
		{
			Print("[DXTR_ExplosionAlert] ERROR: Search and Destroy waypoint prefab is invalid. No groups alerted.", LogLevel.ERROR);
			return;
		}

		array<AIAgent> outAgents = {};
		aiWorld.GetAIAgents(outAgents);

		ref array<SCR_AIGroup> processedGroups = {};

		foreach (AIAgent agent : outAgents)
		{
			if (!agent)
				continue;

			SCR_AIGroup group = SCR_AIGroup.Cast(agent.GetParentGroup());
			if (!group || processedGroups.Contains(group))
				continue;

			processedGroups.Insert(group);

			float dist = vector.Distance(group.GetOrigin(), targetPos);
			if (dist > searchRadius)
				continue;

			if (requiredFaction)
			{
				FactionAffiliationComponent groupFactionComp = FactionAffiliationComponent.Cast(group.FindComponent(FactionAffiliationComponent));
				if (!groupFactionComp)
				{
					IEntity gLeader = group.GetLeaderEntity();
					if (gLeader)
						groupFactionComp = FactionAffiliationComponent.Cast(gLeader.FindComponent(FactionAffiliationComponent));
				}

				if (!groupFactionComp || groupFactionComp.GetAffiliatedFaction() != requiredFaction)
					continue;
			}

			EntitySpawnParams params = new EntitySpawnParams();
			params.Transform[3] = targetPos;

			AIWaypoint wp = AIWaypoint.Cast(GetGame().SpawnEntityPrefab(res, GetGame().GetWorld(), params));
			if (wp)
			{
				wp.SetOrigin(targetPos);
				group.AddWaypointAt(wp, 0);

				if (m_bDebugMode)
					Print(string.Format("[DXTR_ExplosionAlert] Dispatched group %1 (%2m away) to destroyed vehicle at %3", group.GetName(), dist.ToString(), targetPos.ToString()), LogLevel.NORMAL);
			}
		}
	}
}