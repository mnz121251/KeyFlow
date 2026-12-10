using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;

namespace KeyFlow.Settings;

// AI assistant panel — Phase 7, Milestone 6. See AiAssistantPanel.xaml
// for the design. Two gates before any network call:
//   1. PrepareExternal builds the request and shows its full
//      disclosure (provider, endpoint, exact text, key redacted).
//   2. The user must tick the approval checkbox AND press Send.
// SendApprovedAsync re-checks approval, key, and endpoint itself,
// so a missed checkbox can never send by accident. On any failure
// the panel falls back to the offline result and says so.
public partial class AiAssistantPanel : Window
{
    private readonly AppSettings _settings;
    private readonly AiService _ai;
    private PendingExternalRequest? _pending;

    public AiAssistantPanel(AppSettings settings, AiService ai)
    {
        InitializeComponent();
        _settings = settings;
        _ai = ai;
        try
        {
            // Start with the clipboard text, if any — the honest way
            // for a settings-app window to get the user's text (it
            // cannot read the text of other apps).
            if (Clipboard.ContainsText())
                AiPanelInputBox.Text = Clipboard.GetText();
        }
        catch
        {
            // Clipboard unavailable: the user can still type/paste.
        }
        AiPanelStatusText.Text = "Offline actions never send anything. External sends need your approval below.";
    }

    private string SelectedAction() =>
        (AiPanelActionBox.SelectedItem as ComboBoxItem)?.Tag as string ?? "grammar";

    private (string Mapped, string Direction) MapAction(string action)
    {
        var direction = action == "translate_en_bn" ? "en_to_bn" : "bn_to_en";
        var mapped = action switch
        {
            "translate_bn_en" or "translate_en_bn" => "translate",
            _ => action,
        };
        return (mapped, direction);
    }

    private void AiPanelRunOfflineButton_Click(object sender, RoutedEventArgs e)
    {
        var input = AiPanelInputBox.Text;
        if (string.IsNullOrWhiteSpace(input))
        {
            AiPanelResultText.Text = "Type or paste some text above first.";
            return;
        }
        var (mapped, direction) = MapAction(SelectedAction());
        try
        {
            var result = _ai.RunOffline(mapped, input, _settings.AiTone, direction);
            AiPanelResultText.Text = result.Output;
            AiPanelStatusText.Text = result.Disclosure;
        }
        catch (Exception ex)
        {
            AiPanelResultText.Text = "Could not run: " + ex.Message;
        }
    }

    private void AiPanelPrepareButton_Click(object sender, RoutedEventArgs e)
    {
        var input = AiPanelInputBox.Text;
        if (string.IsNullOrWhiteSpace(input))
        {
            AiPanelDisclosureText.Text = "Type or paste some text above first.";
            return;
        }
        try
        {
            _pending = _ai.PrepareExternal(SelectedAction(), input);
            AiPanelDisclosureText.Text = _pending.Disclosure
                + "\n\nTick the approval checkbox and press Send to send it. " +
                  "Nothing has been sent yet.";
            AiPanelResultText.Text = "External request prepared (not sent).";
        }
        catch (Exception ex)
        {
            AiPanelDisclosureText.Text = "Cannot prepare an external request: " + ex.Message
                + " Pick a provider and save an API key first.";
        }
    }

    private async void AiPanelSendButton_Click(object sender, RoutedEventArgs e)
    {
        if (_pending is null)
        {
            AiPanelStatusText.Text = "Prepare an external request first.";
            return;
        }
        if (AiPanelApproveCheck.IsChecked != true)
        {
            AiPanelStatusText.Text = "Tick the approval checkbox first — nothing was sent.";
            return;
        }
        _pending.Approved = true;
        AiPanelSendButton.IsEnabled = false;
        try
        {
            var result = await _ai.SendApprovedAsync(_pending);
            if (result.Sent && !string.IsNullOrEmpty(result.Output))
            {
                AiPanelResultText.Text = result.Output;
                AiPanelStatusText.Text = result.Disclosure;
            }
            else
            {
                // Failure: say so, and fall back to the offline
                // result so the user still gets something useful.
                var (mapped, direction) = MapAction(_pending.Action);
                var offline = _ai.RunOffline(mapped, _pending.Text, _settings.AiTone, direction);
                AiPanelResultText.Text = offline.Output;
                AiPanelStatusText.Text = result.Disclosure + " Offline result shown instead.";
            }
        }
        finally
        {
            AiPanelSendButton.IsEnabled = true;
            _pending = null;
            AiPanelApproveCheck.IsChecked = false;
        }
    }

    private void AiPanelCopyButton_Click(object sender, RoutedEventArgs e)
    {
        if (string.IsNullOrEmpty(AiPanelResultText.Text)) return;
        Clipboard.SetText(AiPanelResultText.Text);
        AiPanelStatusText.Text = "Result copied to the clipboard — paste it where you want it.";
    }

    private void AiPanelCloseButton_Click(object sender, RoutedEventArgs e) => Close();
}
