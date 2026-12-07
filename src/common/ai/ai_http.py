"""KeyFlow AI HTTP client — portable reference twin of
src/app/AiHttpClient.cs. Same payloads, same approval gate, same
redaction. No network call is made anywhere in this file: the tests
cover request building, Describe (redaction), ExtractText, and the
approval gate only.

Rules (mirrored in AiHttpClient.cs):
  * build_request(provider, endpoint, action, text, api_key) returns
    (endpoint, headers, body) — the key goes ONLY into the
    Authorization header, never into the body.
  * describe(...) returns the approval text with "Bearer ***".
  * send() is a stub that enforces the gate: approved=False, or no
    key, or no endpoint, or an unknown provider -> a failed result
    and NO network call. A real send only exists in the C# client.
  * extract_text(provider, body) pulls the model's text out of a
    provider response; unknown shapes return the raw body.

Run:  python3 ai_http.py   (runs the built-in self-check)
"""
import json

TIMEOUT_SECONDS = 30
ENDPOINTS = {
    "OpenAI": "https://api.openai.com/v1/chat/completions",
    "Gemini": "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent",
    "Claude": "https://api.anthropic.com/v1/messages",
}


def build_request(provider, endpoint, action, text, api_key):
    """Return (endpoint, headers, body_dict). Key only in headers."""
    prompt = action + ":\n" + text
    if provider == "OpenAI":
        body = {"model": "gpt-4o-mini", "messages": [
            {"role": "system", "content": "You are a writing assistant. Apply the requested action and return only the result."},
            {"role": "user", "content": prompt}]}
    elif provider == "Gemini":
        body = {"contents": [{"parts": [{"text": prompt}]}]}
    elif provider == "Claude":
        body = {"model": "claude-3-haiku-20240307", "max_tokens": 1024,
                "messages": [{"role": "user", "content": prompt}]}
    else:
        raise ValueError("unknown provider")
    headers = {"Authorization": "Bearer " + api_key,
               "Content-Type": "application/json"}
    if provider == "Claude":
        headers["anthropic-version"] = "2023-06-01"
    return endpoint, headers, body


def describe(provider, endpoint, action, text):
    return (f"Provider: {provider}\nEndpoint: {endpoint}\nAction: {action}\n"
            "Authorization: Bearer *** (key stored encrypted, never shown)\n"
            f"Text to send ({len(text)} characters):\n{text}")


def extract_text(provider, body):
    try:
        data = json.loads(body)
    except (ValueError, TypeError):
        return body[:2000] + ("…" if len(body) > 2000 else "")
    if provider == "OpenAI":
        try:
            return data["choices"][0]["message"]["content"]
        except (KeyError, IndexError, TypeError):
            pass
    if provider == "Gemini":
        try:
            return data["candidates"][0]["content"]["parts"][0]["text"]
        except (KeyError, IndexError, TypeError):
            pass
    if provider == "Claude":
        try:
            return data["content"][0]["text"]
        except (KeyError, IndexError, TypeError):
            pass
    return body[:2000] + ("…" if len(body) > 2000 else "")


def send(provider, endpoint, action, text, api_key, approved):
    """Gate-only stub: returns (success, output, error, sent).
    NEVER performs a network call. The real send lives in C#."""
    if not approved:
        return (False, "", "Not approved — nothing was sent.", False)
    if not api_key:
        return (False, "", "No API key saved (DPAPI).", False)
    if not endpoint:
        return (False, "", "No endpoint for this provider.", False)
    try:
        build_request(provider, endpoint, action, text, api_key)
    except ValueError as exc:
        return (False, "", str(exc), False)
    # Approved + valid, but this twin has no network: report honestly.
    return (False, "", "No network call in the test twin (C# client sends).", False)


if __name__ == "__main__":
    failures = []

    def check(name, got, expected):
        ok = got == expected
        if not ok:
            failures.append(name)
        print(f"{'PASS' if ok else 'FAIL'}: {name}: got {got!r} (expected {expected!r})")

    ep = ENDPOINTS["OpenAI"]
    endpoint, headers, body = build_request("OpenAI", ep, "grammar", "teh cat", "sk-SECRET")
    check("OpenAI endpoint kept", endpoint, ep)
    check("key is in Authorization header only",
          headers["Authorization"], "Bearer sk-SECRET")
    check("key is NOT in the body", "sk-SECRET" in json.dumps(body), False)
    check("OpenAI body has user prompt",
          body["messages"][1]["content"], "grammar:\nteh cat")
    _, h2, b2 = build_request("Gemini", ENDPOINTS["Gemini"], "translate", "ami", "k2")
    check("Gemini body shape", b2["contents"][0]["parts"][0]["text"], "translate:\nami")
    check("Gemini has no anthropic header", "anthropic-version" in h2, False)
    _, h3, b3 = build_request("Claude", ENDPOINTS["Claude"], "rewrite", "hi", "k3")
    check("Claude anthropic-version header", h3["anthropic-version"], "2023-06-01")
    check("Claude model", b3["model"], "claude-3-haiku-20240307")
    try:
        build_request("Bing", ep, "grammar", "x", "k")
        check("unknown provider raises", "no error", "ValueError")
    except ValueError:
        check("unknown provider raises", "ValueError", "ValueError")

    desc = describe("OpenAI", ep, "grammar", "teh cat")
    check("describe redacts the key", "sk-SECRET" in desc, False)
    check("describe shows Bearer ***", "Bearer ***" in desc, True)
    check("describe shows endpoint", ep in desc, True)

    check("extract OpenAI",
          extract_text("OpenAI", '{"choices": [{"message": {"content": "The cat."}}]}'),
          "The cat.")
    check("extract Gemini",
          extract_text("Gemini", '{"candidates": [{"content": {"parts": [{"text": "Hi."}]}}]}'),
          "Hi.")
    check("extract Claude",
          extract_text("Claude", '{"content": [{"text": "Hello."}]}'), "Hello.")
    check("extract unknown shape returns raw body",
          extract_text("OpenAI", '{"weird": 1}'), '{"weird": 1}')

    check("send without approval sends nothing",
          send("OpenAI", ep, "grammar", "x", "k", False),
          (False, "", "Not approved — nothing was sent.", False))
    check("send without key sends nothing",
          send("OpenAI", ep, "grammar", "x", "", True),
          (False, "", "No API key saved (DPAPI).", False))
    check("send without endpoint sends nothing",
          send("OpenAI", "", "grammar", "x", "k", True),
          (False, "", "No endpoint for this provider.", False))
    check("send unknown provider sends nothing",
          send("Bing", ep, "grammar", "x", "k", True),
          (False, "", "unknown provider", False))
    check("timeout is 30 seconds", TIMEOUT_SECONDS, 30)

    print()
    if failures:
        print(f"SOME FAILED ({len(failures)}): {failures}")
        raise SystemExit(1)
    print("ALL PASS")
