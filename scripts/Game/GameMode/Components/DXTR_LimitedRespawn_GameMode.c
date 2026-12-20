// Spawn gate for DXTR_LimitedRespawnComponent.
// Does nothing unless a DXTR_LimitedRespawnComponent is attached to the game mode.
modded class SCR_BaseGameMode
{
	override bool CanPlayerSpawn_S(SCR_SpawnRequestComponent requestComponent, SCR_SpawnHandlerComponent handlerComponent, SCR_SpawnData data, out SCR_ESpawnResult result = SCR_ESpawnResult.SPAWN_NOT_ALLOWED)
	{
		if (!super.CanPlayerSpawn_S(requestComponent, handlerComponent, data, result))
			return false;

		DXTR_LimitedRespawnComponent limits = DXTR_LimitedRespawnComponent.Cast(FindComponent(DXTR_LimitedRespawnComponent));
		if (!limits || !requestComponent)
			return true;

		// The spawn request component sits on the player's controller
		PlayerController controller = PlayerController.Cast(requestComponent.GetOwner());
		if (!controller)
			return true;

		if (!limits.CanPlayerSpawn(controller.GetPlayerId()))
		{
			result = SCR_ESpawnResult.SPAWN_NOT_ALLOWED;
			return false;
		}

		return true;
	}
}