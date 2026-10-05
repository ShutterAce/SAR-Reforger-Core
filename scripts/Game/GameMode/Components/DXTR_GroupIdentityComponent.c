[ComponentEditorProps(category: "GameMode Component", description: "Forces group identity in the Reforger Group UI Menu.")]
class DXTR_GroupIdentityComponentClass : ScriptComponentClass
{
}

class DXTR_GroupIdentityComponent : ScriptComponent
{
	[Attribute("Rattler 1-1", UIWidgets.EditBox, "Custom callsign name for the player group UI")]
	protected string m_sCustomGroupName;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		RplComponent rplComp = RplComponent.Cast(owner.FindComponent(RplComponent));
		if (rplComp && !rplComp.IsMaster())
			return;

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(owner);
		if (gameMode)
		{
			gameMode.GetOnPlayerSpawned().Insert(OnPlayerSpawned);
		}
	}

	protected void OnPlayerSpawned(int playerId, IEntity playerEntity)
	{
		if (!playerEntity)
			return;

		GetGame().GetCallqueue().CallLater(ApplyUIGroupIdentity, 1000, false, playerId);
	}

	protected void ApplyUIGroupIdentity(int playerId)
	{
		SCR_GroupsManagerComponent groupsManager = SCR_GroupsManagerComponent.GetInstance();
		if (!groupsManager)
			return;

		SCR_AIGroup playerGroup = groupsManager.GetPlayerGroup(playerId);
		if (playerGroup)
		{
			// Set custom display name across network
			playerGroup.SetCustomName(m_sCustomGroupName, true);
		}
	}

	override void OnDelete(IEntity owner)
	{
		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(owner);
		if (gameMode)
		{
			gameMode.GetOnPlayerSpawned().Remove(OnPlayerSpawned);
		}
		super.OnDelete(owner);
	}
}