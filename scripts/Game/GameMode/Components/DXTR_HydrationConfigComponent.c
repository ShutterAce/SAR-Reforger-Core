[ComponentEditorProps(category: "GameMode/Components", description: "Toggles hydration mechanics scenario-wide.")]
class DXTR_HydrationConfigComponentClass : ScriptComponentClass {}

class DXTR_HydrationConfigComponent : ScriptComponent
{
	[Attribute("1", UIWidgets.CheckBox, "If checked, hydration is disabled.")]
	protected bool m_bDisableHydration;

	static bool s_bHydrationDisabled = false;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		s_bHydrationDisabled = m_bDisableHydration;
	}

	static bool IsHydrationDisabled()
	{
		return s_bHydrationDisabled;
	}
}