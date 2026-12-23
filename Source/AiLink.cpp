#include "AiLink.h"

namespace led
{
void AiLink::run()
{
    juce::StreamingSocket door;
    for (int i = 0; i < ports && port == 0; ++i) if (door.createListener (firstPort + i, "127.0.0.1")) port = firstPort + i;
    while (port != 0 && ! threadShouldExit())
    {
        const int ready = door.waitUntilReady (true, 200);
        if (ready < 0) break;
        if (ready == 0) continue;
        if (const std::unique_ptr<juce::StreamingSocket> s { door.waitForNextConnection() }) talk (*s);
    }
    port = 0;
}

void AiLink::talk (juce::StreamingSocket& s)
{
    juce::MemoryOutputStream line;
    char c[4096];
    for (int waited = 0; waited < 3000 && ! threadShouldExit();)
    {
        const int ready = s.waitUntilReady (true, 100);
        if (ready < 0) return;
        if (ready == 0) { waited += 100; continue; }
        const int n = s.read (c, sizeof (c), false);
        if (n <= 0) return;
        const auto* end = std::find (c, c + n, '\n');
        line.write (c, (size_t) (end - c));
        if (line.getDataSize() > 1 << 20) return;
        // A web page can also knock here: its first line is "POST / ...", so anything but JSON ends the talk.
        if (line.getDataSize() > 0 && *static_cast<const char*> (line.getData()) != '{') return;
        if (end == c + n) continue;

        struct Job { juce::var request, reply; juce::WaitableEvent done; };
        auto job = std::make_shared<Job>();
        if (juce::JSON::parse (line.toString(), job->request).failed()) return;
        juce::MessageManager::callAsync ([job, h = handler] { job->reply = h (job->request); job->done.signal(); });
        for (int i = 0; i < 100 && ! threadShouldExit(); ++i)
            if (job->done.wait (100))
            {
                const auto out = juce::JSON::toString (job->reply, true) + "\n";
                const auto* data = out.toRawUTF8();
                for (int at = 0, all = (int) out.getNumBytesAsUTF8(); at < all;)
                {
                    const int sent = s.write (data + at, all - at);
                    if (sent <= 0) return;
                    at += sent;
                }
                return;
            }
        return;
    }
}
} // namespace led
