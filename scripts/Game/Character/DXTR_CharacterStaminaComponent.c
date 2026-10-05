modded class SCR_CharacterStaminaComponent : CharacterStaminaComponent
{
	override float GetHydration()
	{
		if (DXTR_HydrationConfigComponent.IsHydrationDisabled())
			return HYDRATION_MAXIMUM;

		return super.GetHydration();
	}

	override void OnStaminaDrain(float pDrain)
	{
		if (DXTR_HydrationConfigComponent.IsHydrationDisabled())
		{
			m_fTimeOfDehydration = 0;
			m_fHydrationDrain = 0;
			m_bShowDehydrationWarning = false;
		}

		super.OnStaminaDrain(pDrain);
	}
}