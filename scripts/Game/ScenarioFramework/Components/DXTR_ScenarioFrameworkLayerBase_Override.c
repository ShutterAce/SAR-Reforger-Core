modded class SCR_ScenarioFrameworkLayerBase
{
	override void FinishInit()
	{
		Print(string.Format("DXTR_SF_DEBUG: FinishInit starting on Layer: '%1'", GetName()), LogLevel.WARNING);
		super.FinishInit();
	}

	override void InitChild(SCR_ScenarioFrameworkLayerBase child)
	{
		if (child)
			Print(string.Format("DXTR_SF_DEBUG: InitChild called for child layer: '%1' under parent: '%2'", child.GetName(), GetName()), LogLevel.NORMAL);
			
		super.InitChild(child);
	}
}