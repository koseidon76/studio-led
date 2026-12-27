// Talks to an Anycubic Kobra in LAN mode: HTTP to say hello, then MQTT over TLS, with what Windows already has.
// Protocol learnt from github.com/fralapo/kobra-x-mcp and github.com/grunna/ha-anycubic-kobra-x-lan (both MIT).
#include "Printer.h"
#include <juce_cryptography/juce_cryptography.h>
#include <vector>
#include <windows.h>
#define SECURITY_WIN32
#include <security.h>
#include <schannel.h>
#include <bcrypt.h>

namespace led
{
namespace
{
using Bytes = std::vector<char>;

juce::String md5 (const juce::String& s) { return juce::MD5 (s.toUTF8()).toHexString(); }

//==============================================================================
juce::var http (const juce::String& host, const char* method, const juce::String& path, const std::function<bool()>& stop)
{
    juce::StreamingSocket s;
    if (! s.connect (host, 18910, 4000)) return {};
    const auto req = juce::String (method) + " " + path + " HTTP/1.1\r\nHost: " + host + ":18910\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    if (s.write (req.toRawUTF8(), (int) req.getNumBytesAsUTF8()) < 0) return {};
    juce::MemoryOutputStream all;
    char buf[4096];
    const auto end = juce::Time::getMillisecondCounter() + 6000;
    while (! stop() && juce::Time::getMillisecondCounter() < end && all.getDataSize() < 200000)
    {
        const int ready = s.waitUntilReady (true, 300);
        if (ready < 0) break;
        if (ready == 0) continue;
        const int n = s.read (buf, sizeof buf, false);
        if (n <= 0) break;
        all.write (buf, (size_t) n);
        const auto text = all.toString();
        const auto head = text.upToFirstOccurrenceOf ("\r\n\r\n", false, false);
        const auto len = head.fromFirstOccurrenceOf ("content-length:", false, true).getIntValue();
        if (len > 0 && text.contains ("\r\n\r\n") && all.getDataSize() >= head.getNumBytesAsUTF8() + 4 + (size_t) len) break;
        if (head.containsIgnoreCase ("chunked") && text.endsWith ("0\r\n\r\n")) break;
    }
    const auto text = all.toString();
    if (! text.upToFirstOccurrenceOf ("\r\n", false, false).contains (" 200")) return {};
    // The body is one JSON object: taking it from brace to brace also skips the chunk sizes of a short reply.
    const auto body = text.fromFirstOccurrenceOf ("\r\n\r\n", false, false);
    return juce::JSON::parse (body.substring (body.indexOfChar ('{'), body.lastIndexOfChar ('}') + 1));
}

juce::String decrypt (const juce::String& base64, const juce::String& key, const juce::String& ivText)
{
    juce::MemoryOutputStream in;
    if (! juce::Base64::convertFromBase64 (in, base64) || in.getDataSize() == 0 || key.length() != 16) return {};
    UCHAR iv[16] {};
    std::memcpy (iv, ivText.toRawUTF8(), juce::jmin ((size_t) 16, ivText.getNumBytesAsUTF8()));
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE k = nullptr;
    std::vector<UCHAR> out (in.getDataSize() + 16);
    ULONG n = 0;
    bool ok = BCryptOpenAlgorithmProvider (&alg, BCRYPT_AES_ALGORITHM, nullptr, 0) == 0
        && BCryptSetProperty (alg, BCRYPT_CHAINING_MODE, (PUCHAR) BCRYPT_CHAIN_MODE_CBC, sizeof (BCRYPT_CHAIN_MODE_CBC), 0) == 0
        && BCryptGenerateSymmetricKey (alg, &k, nullptr, 0, (PUCHAR) key.toRawUTF8(), 16, 0) == 0
        && BCryptDecrypt (k, (PUCHAR) in.getData(), (ULONG) in.getDataSize(), nullptr, iv, 16, out.data(), (ULONG) out.size(), &n, BCRYPT_BLOCK_PADDING) == 0;
    if (k) BCryptDestroyKey (k);
    if (alg) BCryptCloseAlgorithmProvider (alg, 0);
    return ok ? juce::String::fromUTF8 ((const char*) out.data(), (int) n) : juce::String();
}

//==============================================================================
// TLS with the Windows library. The printer has a self-signed certificate, so it is accepted as it is.
class Tls
{
public:
    ~Tls()
    {
        if (haveCtx) DeleteSecurityContext (&ctx);
        if (haveCred) FreeCredentialsHandle (&cred);
    }
    bool open (const juce::String& host, int port)
    {
        if (! sock.connect (host, port, 5000)) return false;
        SCHANNEL_CRED c {};
        c.dwVersion = SCHANNEL_CRED_VERSION;
        c.grbitEnabledProtocols = SP_PROT_TLS1_2_CLIENT;
        c.dwFlags = SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS;
        if (AcquireCredentialsHandleW (nullptr, (LPWSTR) UNISP_NAME_W, SECPKG_CRED_OUTBOUND, nullptr, &c, nullptr, nullptr, &cred, nullptr) != SEC_E_OK) return false;
        haveCred = true;
        DWORD flags = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM | ISC_REQ_MANUAL_CRED_VALIDATION;
        for (int round = 0; round < 40; ++round)
        {
            SecBuffer ib[2] { { (ULONG) in.size(), SECBUFFER_TOKEN, in.data() }, { 0, SECBUFFER_EMPTY, nullptr } };
            SecBuffer ob[1] { { 0, SECBUFFER_TOKEN, nullptr } };
            SecBufferDesc id { SECBUFFER_VERSION, 2, ib }, od { SECBUFFER_VERSION, 1, ob };
            DWORD attrs = 0;
            const bool first = ! haveCtx;
            const auto st = InitializeSecurityContextW (&cred, first ? nullptr : &ctx, (SEC_WCHAR*) host.toWideCharPointer(), flags, 0, 0,
                                                        first ? nullptr : &id, 0, &ctx, &od, &attrs, nullptr);
            if (first && ! FAILED (st)) haveCtx = true;
            if (ob[0].pvBuffer != nullptr)
            {
                const bool sent = ob[0].cbBuffer == 0 || writeAll ((const char*) ob[0].pvBuffer, (int) ob[0].cbBuffer);
                FreeContextBuffer (ob[0].pvBuffer);
                if (! sent) return false;
            }
            if (st == SEC_E_INCOMPLETE_MESSAGE) { if (fill (5000) <= 0) return false; continue; }
            if (st == SEC_I_INCOMPLETE_CREDENTIALS) { flags |= ISC_REQ_USE_SUPPLIED_CREDS; continue; }
            if (st != SEC_E_OK && st != SEC_I_CONTINUE_NEEDED) return false;
            keepExtra (ib[1].BufferType == SECBUFFER_EXTRA ? ib[1].cbBuffer : 0);
            if (st == SEC_E_OK) return QueryContextAttributesW (&ctx, SECPKG_ATTR_STREAM_SIZES, &sizes) == SEC_E_OK;
            if (in.empty() && fill (5000) <= 0) return false;
        }
        return false;
    }
    bool send (const Bytes& b)
    {
        if (b.size() > sizes.cbMaximumMessage) return false;
        Bytes m (sizes.cbHeader + b.size() + sizes.cbTrailer);
        std::memcpy (m.data() + sizes.cbHeader, b.data(), b.size());
        SecBuffer sb[4] { { sizes.cbHeader, SECBUFFER_STREAM_HEADER, m.data() }, { (ULONG) b.size(), SECBUFFER_DATA, m.data() + sizes.cbHeader },
                          { sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, m.data() + sizes.cbHeader + b.size() }, { 0, SECBUFFER_EMPTY, nullptr } };
        SecBufferDesc d { SECBUFFER_VERSION, 4, sb };
        return EncryptMessage (&ctx, 0, &d, 0) == SEC_E_OK && writeAll (m.data(), (int) (sb[0].cbBuffer + sb[1].cbBuffer + sb[2].cbBuffer));
    }
    // Adds what arrived to out. False when the connection is over.
    bool receive (Bytes& out, int waitMs)
    {
        if (in.empty()) { const int n = fill (waitMs); if (n < 0) return false; if (n == 0) return true; }
        while (! in.empty())
        {
            SecBuffer sb[4] { { (ULONG) in.size(), SECBUFFER_DATA, in.data() }, {}, {}, {} };
            SecBufferDesc d { SECBUFFER_VERSION, 4, sb };
            const auto st = DecryptMessage (&ctx, &d, 0, nullptr);
            if (st == SEC_E_INCOMPLETE_MESSAGE) return fill (waitMs) >= 0;
            if (st != SEC_E_OK) return false;
            ULONG extra = 0;
            for (auto& b : sb)
            {
                if (b.BufferType == SECBUFFER_DATA) out.insert (out.end(), (char*) b.pvBuffer, (char*) b.pvBuffer + b.cbBuffer);
                if (b.BufferType == SECBUFFER_EXTRA) extra = b.cbBuffer;
            }
            keepExtra (extra);
        }
        return true;
    }
private:
    void keepExtra (ULONG n) { in.erase (in.begin(), in.end() - (std::ptrdiff_t) n); }
    int fill (int waitMs) // bytes read, 0 = nothing yet, -1 = closed
    {
        const int r = sock.waitUntilReady (true, waitMs);
        if (r <= 0) return r;
        char buf[8192];
        const int n = sock.read (buf, sizeof buf, false);
        if (n <= 0) return -1;
        in.insert (in.end(), buf, buf + n);
        return n;
    }
    bool writeAll (const char* p, int n)
    {
        while (n > 0) { const int w = sock.write (p, n); if (w <= 0) return false; p += w; n -= w; }
        return true;
    }
    juce::StreamingSocket sock;
    CredHandle cred {};
    CtxtHandle ctx {};
    SecPkgContext_StreamSizes sizes {};
    bool haveCred = false, haveCtx = false;
    Bytes in;
};

//==============================================================================
// The few MQTT 3.1.1 packets needed.
void addText (Bytes& b, const juce::String& s)
{
    const auto n = s.getNumBytesAsUTF8();
    b.push_back ((char) (n >> 8)); b.push_back ((char) n);
    b.insert (b.end(), s.toRawUTF8(), s.toRawUTF8() + n);
}
Bytes packet (int type, const Bytes& body)
{
    Bytes p { (char) type };
    auto n = body.size();
    do { auto c = n % 128; n /= 128; if (n > 0) c |= 128; p.push_back ((char) c); } while (n > 0);
    p.insert (p.end(), body.begin(), body.end());
    return p;
}
// Takes one whole packet from the front. 0 = not there yet, -1 = nonsense.
int takePacket (Bytes& in, Bytes& body)
{
    size_t len = 0, i = 1;
    for (int shift = 0;; shift += 7, ++i)
    {
        if (i >= in.size()) return 0;
        if (shift > 21) return -1;
        len |= (size_t) (in[i] & 127) << shift;
        if ((in[i] & 128) == 0) break;
    }
    ++i;
    if (len > 2000000) return -1;
    if (in.size() < i + len) return 0;
    const int type = (juce::uint8) in[0];
    body.assign (in.begin() + (std::ptrdiff_t) i, in.begin() + (std::ptrdiff_t) (i + len));
    in.erase (in.begin(), in.begin() + (std::ptrdiff_t) (i + len));
    return type;
}
}

//==============================================================================
PrinterService::Status readKobra (const juce::String& host, const std::function<bool()>& stop, const std::function<void (const PrintData&)>& got)
{
    using S = PrinterService::Status;
    const auto info = http (host, "GET", "/info", stop);
    if (! info.isObject()) return S::notFound;
    const auto token = info["token"].toString();
    if (info["ctrlType"].toString() != "lan" || token.length() != 32) return S::lanOff;

    juce::Random rnd (juce::Time::currentTimeMillis());
    juce::String nonce;
    for (int i = 0; i < 6; ++i) nonce << juce::String::charToString ((juce::juce_wchar) ('a' + rnd.nextInt (26)));
    const juce::String ts (juce::Time::currentTimeMillis());
    const auto me = md5 ("Studio LED " + juce::SystemStats::getComputerName()).toUpperCase();   // the same every time, and it says nothing about the PC
    auto path = info["ctrlInfoUrl"].toString().fromFirstOccurrenceOf ("://", false, false).fromFirstOccurrenceOf ("/", true, false).upToFirstOccurrenceOf ("?", false, false);
    if (path.isEmpty()) path = "/ctrl";
    const auto ctrl = http (host, "POST", path + "?ts=" + ts + "&nonce=" + nonce + "&sign=" + md5 (md5 (token.substring (0, 16)) + ts + nonce) + "&did=" + me, stop);
    const auto login = juce::JSON::parse (decrypt (ctrl["data"]["info"].toString(), token.substring (16), ctrl["data"]["token"].toString()));
    if (! login.isObject()) return S::refused;
    if (stop()) return S::loading;

    const int port = login["broker"].toString().fromLastOccurrenceOf (":", false, false).getIntValue();
    Tls tls;
    if (! tls.open (host, port > 0 ? port : 9883)) return S::refused;

    Bytes b;
    addText (b, "MQTT");
    b.push_back (4); b.push_back (static_cast<char> (-62)); /* 0xC2 */ b.push_back (0); b.push_back (60);   // user + password, clean session, 60 s
    addText (b, "studio-led-" + me.substring (0, 8));
    addText (b, login["username"].toString());
    addText (b, login["password"].toString());
    if (! tls.send (packet (0x10, b))) return S::refused;

    const juce::String base ("anycubic/anycubicCloud/v1/");
    const auto id = info["modelId"].toString() + "/" + login["deviceId"].toString();
    const auto ask = [&]                                   // the only message this program can send
    {
        Bytes q;
        addText (q, base + "web/printer/" + id + "/info");
        const auto text = "{\"type\":\"info\",\"action\":\"query\",\"msgid\":\"" + juce::Uuid().toDashedString()
                        + "\",\"timestamp\":" + juce::String (juce::Time::currentTimeMillis()) + ",\"data\":{}}";
        q.insert (q.end(), text.toRawUTF8(), text.toRawUTF8() + text.getNumBytesAsUTF8());
        return tls.send (packet (0x30, q));
    };

    Bytes in, body;
    bool ready = false;
    auto lastInfo = juce::Time::getMillisecondCounter(), lastAsk = lastInfo;
    while (! stop())
    {
        if (! tls.receive (in, 500)) return S::lost;
        for (;;)
        {
            const int type = takePacket (in, body);
            if (type == 0) break;
            if (type < 0) return S::lost;
            if ((type & 0xF0) == 0x20)                     // connected?
            {
                if (body.size() < 2 || body[1] != 0) return S::refused;
                Bytes s { 0, 1 };
                addText (s, base + "printer/public/" + id + "/info/report");
                s.push_back (0);
                if (! tls.send (packet (0x82, s))) return S::lost;
            }
            if ((type & 0xF0) == 0x90) { ready = true; if (! ask()) return S::lost; lastAsk = juce::Time::getMillisecondCounter(); }
            if ((type & 0xF0) == 0x30 && body.size() > 2)
            {
                const size_t skip = 2 + ((size_t) (juce::uint8) body[0] << 8 | (juce::uint8) body[1]) + ((type & 6) ? 2 : 0);
                PrintData d;
                if (skip < body.size() && parseKobra (juce::JSON::parse (juce::String::fromUTF8 (body.data() + skip, (int) (body.size() - skip))), d))
                {
                    got (d);
                    lastInfo = juce::Time::getMillisecondCounter();
                }
            }
        }
        const auto now = juce::Time::getMillisecondCounter();
        if (now - lastInfo > 45000) return S::lost;
        if (ready && now - lastAsk >= 10000) { if (! ask()) return S::lost; lastAsk = now; }   // also keeps the line alive
    }
    return S::loading;
}
} // namespace led
