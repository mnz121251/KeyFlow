using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// Windows DPAPI wrapper — protects the AI API key at rest.
// The key is encrypted with the current Windows user's credentials
// (CryptProtectData, CurrentUser scope) and stored in
// %AppData%\KeyFlow\ai_key.bin. It can only be decrypted by the same
// Windows user on the same machine, and it is never written in plain
// text. Every method swallows failures and returns null/false — DPAPI
// problems must never crash the settings UI, and a failed protect
// means the caller stores NOTHING.
public static class Dpapi
{
    [StructLayout(LayoutKind.Sequential)]
    private struct DATA_BLOB
    {
        public int cbData;
        public IntPtr pbData;
    }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct CRYPTPROTECT_PROMPTSTRUCT
    {
        public int cbSize;
        public int dwPromptFlags;
        public IntPtr hwndApp;
        public string? szPrompt;
    }

    [DllImport("crypt32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    private static extern bool CryptProtectData(
        ref DATA_BLOB pDataIn,
        string? szDataDescr,
        ref DATA_BLOB pOptionalEntropy,
        IntPtr pvReserved,
        ref CRYPTPROTECT_PROMPTSTRUCT pPromptStruct,
        int dwFlags,
        out DATA_BLOB pDataOut);

    [DllImport("crypt32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    private static extern bool CryptUnprotectData(
        ref DATA_BLOB pDataIn,
        out string? pszDataDescr,
        ref DATA_BLOB pOptionalEntropy,
        IntPtr pvReserved,
        ref CRYPTPROTECT_PROMPTSTRUCT pPromptStruct,
        int dwFlags,
        out DATA_BLOB pDataOut);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr LocalFree(IntPtr hMem);

    private const int CRYPTPROTECT_UI_FORBIDDEN = 0x1;

    public static byte[]? Protect(byte[] plainBytes)
    {
        if (plainBytes is null || plainBytes.Length == 0) return null;
        IntPtr plainPtr = IntPtr.Zero;
        try
        {
            plainPtr = Marshal.AllocHGlobal(plainBytes.Length);
            Marshal.Copy(plainBytes, 0, plainPtr, plainBytes.Length);
            var inBlob = new DATA_BLOB { cbData = plainBytes.Length, pbData = plainPtr };
            var entropy = new DATA_BLOB();
            var prompt = new CRYPTPROTECT_PROMPTSTRUCT { cbSize = Marshal.SizeOf<CRYPTPROTECT_PROMPTSTRUCT>() };
            if (!CryptProtectData(ref inBlob, null, ref entropy, IntPtr.Zero, ref prompt,
                    CRYPTPROTECT_UI_FORBIDDEN, out var outBlob))
                return null;
            try
            {
                var result = new byte[outBlob.cbData];
                Marshal.Copy(outBlob.pbData, result, 0, outBlob.cbData);
                return result;
            }
            finally
            {
                LocalFree(outBlob.pbData);
            }
        }
        catch
        {
            return null;
        }
        finally
        {
            if (plainPtr != IntPtr.Zero) Marshal.FreeHGlobal(plainPtr);
        }
    }

    public static byte[]? Unprotect(byte[] protectedBytes)
    {
        if (protectedBytes is null || protectedBytes.Length == 0) return null;
        IntPtr protectedPtr = IntPtr.Zero;
        try
        {
            protectedPtr = Marshal.AllocHGlobal(protectedBytes.Length);
            Marshal.Copy(protectedBytes, 0, protectedPtr, protectedBytes.Length);
            var inBlob = new DATA_BLOB { cbData = protectedBytes.Length, pbData = protectedPtr };
            var entropy = new DATA_BLOB();
            var prompt = new CRYPTPROTECT_PROMPTSTRUCT { cbSize = Marshal.SizeOf<CRYPTPROTECT_PROMPTSTRUCT>() };
            if (!CryptUnprotectData(ref inBlob, out _, ref entropy, IntPtr.Zero, ref prompt,
                    CRYPTPROTECT_UI_FORBIDDEN, out var outBlob))
                return null;
            try
            {
                var result = new byte[outBlob.cbData];
                Marshal.Copy(outBlob.pbData, result, 0, outBlob.cbData);
                return result;
            }
            finally
            {
                LocalFree(outBlob.pbData);
            }
        }
        catch
        {
            return null;
        }
        finally
        {
            if (protectedPtr != IntPtr.Zero) Marshal.FreeHGlobal(protectedPtr);
        }
    }

    public static byte[]? ProtectString(string plainText)
    {
        if (string.IsNullOrEmpty(plainText)) return null;
        try
        {
            return Protect(Encoding.UTF8.GetBytes(plainText));
        }
        catch
        {
            return null;
        }
    }

    public static string? UnprotectString(byte[] protectedBytes)
    {
        try
        {
            var plain = Unprotect(protectedBytes);
            return plain is null ? null : Encoding.UTF8.GetString(plain);
        }
        catch
        {
            return null;
        }
    }
}
