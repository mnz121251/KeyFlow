"""KeyFlow clipboard-store encryption — portable reference twin of
the DPAPI encryption in src/app/ClipboardStore.cs (and the C++
encryptor hook in src/tsf/ClipboardManager.cpp).

Format (all three agree):
  * Plain (pre-1.0): {"items": [...]} — readable by anyone.
  * Encrypted (1.0): {"format": "dpapi-v1", "data": "<base64>"}
    where "data" is the DPAPI-encrypted bytes of the plain JSON,
    base64-encoded so the file stays plain ASCII.

On Windows the transform IS DPAPI (CryptProtectData, current-user
scope — see Dpapi.cs / DpapiCrypto.cpp). This Python twin cannot
call DPAPI, so its tests use a clearly-labelled TEST transform
(base64 of the reversed bytes) to prove the FORMAT and MIGRATION
logic only — never as a real encryption claim.

Rules:
  * is_encrypted(text): True only for the dpapi-v1 format.
  * encrypt_store(items_json, transform): plain JSON -> encrypted file text.
  * decrypt_store(file_text, transform): encrypted file text -> plain
    JSON, or None on any failure (corrupt data, wrong format).
    A failure must never raise and never return partial items.
  * migrate(plain_file_text, transform): a plain store becomes an
    encrypted store with the same items; an already-encrypted store
    is returned unchanged; garbage returns None.

Run:  python3 clipboard_encryption.py   (runs the built-in self-check)
"""
import base64
import json


def test_transform(data: bytes) -> bytes:
    """TEST ONLY — NOT DPAPI, NOT encryption. Reverses the bytes so
    the format/migration logic can be exercised on Linux."""
    return data[::-1]


def test_untransform(data: bytes) -> bytes:
    return data[::-1]


def is_encrypted(file_text):
    try:
        data = json.loads(file_text)
    except (ValueError, TypeError):
        return False
    return isinstance(data, dict) and data.get("format") == "dpapi-v1"


def encrypt_store(items_json, transform):
    payload = base64.b64encode(transform(items_json.encode("utf-8"))).decode("ascii")
    return json.dumps({"format": "dpapi-v1", "data": payload}, indent=2) + "\n"


def decrypt_store(file_text, transform):
    """Decrypt and validate: the result must be a store object
    (a dict with an "items" list). A wrong key/transform produces
    garbage bytes that are not a valid store — that returns None,
    never partial items. (This check is what caught a real bug in
    the first draft of this twin: it returned the garbage.)"""
    try:
        data = json.loads(file_text)
        if not isinstance(data, dict) or data.get("format") != "dpapi-v1":
            return None
        raw = base64.b64decode(data["data"], validate=True)
        plain = transform(raw).decode("utf-8")
        parsed = json.loads(plain)
        if not isinstance(parsed, dict) or "items" not in parsed:
            return None
        return plain
    except Exception:
        return None


def migrate(plain_file_text, transform):
    """Plain store -> encrypted store, same items. Already-encrypted
    input is returned unchanged. Garbage -> None."""
    if is_encrypted(plain_file_text):
        return plain_file_text
    try:
        data = json.loads(plain_file_text)
        if not isinstance(data, dict) or "items" not in data:
            return None
    except (ValueError, TypeError):
        return None
    return encrypt_store(json.dumps(data, ensure_ascii=False), transform)


if __name__ == "__main__":
    failures = []

    def check(name, got, expected):
        ok = got == expected
        if not ok:
            failures.append(name)
        print(f"{'PASS' if ok else 'FAIL'}: {name}: got {got!r} (expected {expected!r})")

    plain = json.dumps({"items": [{"id": 1, "text": "hello", "kind": "text"}]},
                     ensure_ascii=False)
    check("plain store is not encrypted", is_encrypted(plain), False)
    enc = encrypt_store(plain, test_transform)
    check("encrypted store is detected", is_encrypted(enc), True)
    check("encrypted file does not contain the plain text",
          "hello" in enc, False)
    check("decrypt round-trips the items",
          json.loads(decrypt_store(enc, test_untransform)), json.loads(plain))
    check("migrate keeps the items",
          json.loads(decrypt_store(migrate(plain, test_transform), test_untransform)),
          json.loads(plain))
    check("migrate of an encrypted store is unchanged",
          migrate(enc, test_transform), enc)
    check("migrate of garbage returns None", migrate("not json", test_transform), None)
    check("decrypt of garbage returns None",
          decrypt_store("not json", test_untransform), None)
    check("decrypt of plain store returns None",
          decrypt_store(plain, test_untransform), None)
    check("decrypt with wrong transform fails safely",
          decrypt_store(enc, lambda b: b + b"!"), None)

    print()
    if failures:
        print(f"SOME FAILED ({len(failures)}): {failures}")
        raise SystemExit(1)
    print("ALL PASS")
