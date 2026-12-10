using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// AI HTTP client — Phase 7, Milestone 6.
//
// Provider-independent: the caller supplies the provider name, the
// endpoint (AiService.EndpointFor), the action, the text, and the
// API key (read from DPAPI storage — see AiService.GetApiKey).
// The key is NEVER written to any log, disclosure, exception
// message, or result object: BuildRequest keeps it only in the
// Authorization header of the outgoing HttpRequestMessage, and
// Describe() returns the redacted form ("Authorization: Bearer
// ***") for display.
//
// Safety rules, all enforced here and in the Python twin
// (src/common/ai/ai_http.py — same payloads, same gating):
//   * SendAsync refuses to run unless `approved` is true — the
//     caller must have shown the exact request to the user and
//     received explicit approval first. An unapproved call returns
//     a failed result, it never sends.
//   * No key, no provider, or an unknown provider -> failed result,
//     no network call.
//   * 30-second timeout; network / timeout / non-2xx responses are
//     returned as failed results, never thrown — the caller falls
//     back to the offline engine (AiService.RunOffline).
//   * No network call is made by any test in this repo: the tests
//     cover BuildRequest, Describe, and the approval gate only.
//     There is no live provider call anywhere in the codebase.
public sealed record AiHttpResult(
    bool Success,
    string Output,
    string Error,
    int StatusCode,
    bool Sent);

public sealed class AiHttpClient
{
    public static readonly TimeSpan DefaultTimeout = TimeSpan.FromSeconds(30);

    private readonly HttpClient _http;

    public AiHttpClient(HttpClient? http = null)
    {
        _http = http ?? new HttpClient { Timeout = DefaultTimeout };
    }

    // Build the outgoing request for a provider. The API key goes
    // ONLY into the Authorization header — never into the JSON body
    // and never into any string this method returns for display.
    // Throws ArgumentException for an unknown provider.
    public static HttpRequestMessage BuildRequest(string provider, string endpoint,
                                                  string action, string text, string apiKey)
    {
        var body = provider switch
        {
            "OpenAI" => JsonSerializer.Serialize(new
            {
                model = "gpt-4o-mini",
                messages = new[]
                {
                    new { role = "system", content = "You are a writing assistant. Apply the requested action and return only the result." },
                    new { role = "user", content = action + ":\n" + text },
                },
            }),
            "Gemini" => JsonSerializer.Serialize(new
            {
                contents = new[]
                {
                    new { parts = new[] { new { text = action + ":\n" + text } } },
                },
            }),
            "Claude" => JsonSerializer.Serialize(new
            {
                model = "claude-3-haiku-20240307",
                max_tokens = 1024,
                messages = new[]
                {
                    new { role = "user", content = action + ":\n" + text },
                },
            }),
            _ => throw new ArgumentException("unknown provider", nameof(provider)),
        };
        var request = new HttpRequestMessage(HttpMethod.Post, endpoint)
        {
            Content = new StringContent(body, Encoding.UTF8, "application/json"),
        };
        request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", apiKey);
        if (provider == "Claude")
            request.Headers.Add("anthropic-version", "2023-06-01");
        return request;
    }

    // Display form of a request: endpoint + action + body, with the
    // key redacted. This is what the approval UI shows the user.
    public static string Describe(string provider, string endpoint, string action, string text) =>
        $"Provider: {provider}\nEndpoint: {endpoint}\nAction: {action}\n" +
        $"Authorization: Bearer *** (key stored encrypted, never shown)\n" +
        $"Text to send ({text.Length} characters):\n{text}";

    public async Task<AiHttpResult> SendAsync(string provider, string endpoint,
                                              string action, string text, string apiKey,
                                              bool approved,
                                              CancellationToken cancellationToken = default)
    {
        if (!approved)
            return new AiHttpResult(false, "", "Not approved — nothing was sent.", 0, false);
        if (string.IsNullOrWhiteSpace(apiKey))
            return new AiHttpResult(false, "", "No API key saved (DPAPI).", 0, false);
        if (string.IsNullOrWhiteSpace(endpoint))
            return new AiHttpResult(false, "", "No endpoint for this provider.", 0, false);
        HttpRequestMessage request;
        try
        {
            request = BuildRequest(provider, endpoint, action, text, apiKey);
        }
        catch (ArgumentException ex)
        {
            return new AiHttpResult(false, "", ex.Message, 0, false);
        }
        try
        {
            using var response = await _http.SendAsync(request, cancellationToken);
            var body = await response.Content.ReadAsStringAsync(cancellationToken);
            if (!response.IsSuccessStatusCode)
                return new AiHttpResult(false, "",
                    $"Provider returned HTTP {(int)response.StatusCode}. Nothing was applied.",
                    (int)response.StatusCode, true);
            return new AiHttpResult(true, ExtractText(provider, body), "", (int)response.StatusCode, true);
        }
        catch (TaskCanceledException)
        {
            return new AiHttpResult(false, "", "Request timed out after 30 seconds. Nothing was applied.", 0, true);
        }
        catch (HttpRequestException ex)
        {
            return new AiHttpResult(false, "", "Network error: " + ex.Message + " Nothing was applied.", 0, true);
        }
    }

    // Best-effort extraction of the model's text from a provider
    // response. Unknown shapes return the raw body (truncated) so
    // the user sees what came back instead of a silent empty result.
    public static string ExtractText(string provider, string body)
    {
        try
        {
            using var doc = JsonDocument.Parse(body);
            var root = doc.RootElement;
            if (provider == "OpenAI" &&
                root.TryGetProperty("choices", out var choices) && choices.GetArrayLength() > 0 &&
                choices[0].TryGetProperty("message", out var msg) &&
                msg.TryGetProperty("content", out var content))
                return content.GetString() ?? "";
            if (provider == "Gemini" &&
                root.TryGetProperty("candidates", out var cands) && cands.GetArrayLength() > 0 &&
                cands[0].TryGetProperty("content", out var cContent) &&
                cContent.TryGetProperty("parts", out var parts) && parts.GetArrayLength() > 0 &&
                parts[0].TryGetProperty("text", out var text))
                return text.GetString() ?? "";
            if (provider == "Claude" &&
                root.TryGetProperty("content", out var cBlocks) && cBlocks.GetArrayLength() > 0 &&
                cBlocks[0].TryGetProperty("text", out var cText))
                return cText.GetString() ?? "";
        }
        catch (JsonException)
        {
            // Fall through to the raw-body return below.
        }
        return body.Length > 2000 ? body[..2000] + "…" : body;
    }
}
