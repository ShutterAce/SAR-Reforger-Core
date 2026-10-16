class SCR_FactionDisclaimerDialog : DialogUI
{
    protected static const string DIALOG_LAYOUT = "{UI/layouts/Menus/Dialogs/FactionDisclaimerDialog.layout}";

    static void ShowDisclaimer(FactionKey factionKey, string title, string message, int lives)
    {
        SCR_ConfigurableDialogUi dialog = SCR_ConfigurableDialogUi.CreateFromPreset(
            DIALOG_LAYOUT,
            title
        );

        if (!dialog)
            return;

        dialog.SetMessage(string.Format("%1\n\nStarting Lives: %2", message, lives));
    }
}