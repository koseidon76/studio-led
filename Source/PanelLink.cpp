#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Bluetooth.Advertisement.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Storage.Streams.h>
#include "PanelLink.h"
#include <condition_variable>
#include <functional>
#include <mutex>
#include <stdexcept>

namespace led
{
namespace bt = winrt::Windows::Devices::Bluetooth;
namespace adv = winrt::Windows::Devices::Bluetooth::Advertisement;
namespace gatt = winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;
namespace streams = winrt::Windows::Storage::Streams;
using winrt::Windows::Foundation::AsyncStatus;

static constexpr winrt::guid shortUuid (std::uint32_t id)
{
    return { id, 0x0000, 0x1000, { 0x80, 0x00, 0x00, 0x80, 0x5f, 0x9b, 0x34, 0xfb } };
}

struct Cancelled {};

// Waits for a Windows async call, giving up on timeout or as soon as "stop" says so.
template <typename Op, typename Stop>
static auto await (Op op, int timeoutMs, Stop stop)
{
    auto done = std::make_shared<winrt::handle> (CreateEventW (nullptr, TRUE, FALSE, nullptr));
    op.Completed ([done] (auto&&, auto&&) { SetEvent (done->get()); });
    const auto start = GetTickCount64();
    while (WaitForSingleObject (done->get(), 30) != WAIT_OBJECT_0)
    {
        if (stop()) { op.Cancel(); throw Cancelled(); }
        if (GetTickCount64() - start > (ULONGLONG) timeoutMs) { op.Cancel(); throw std::runtime_error ("Bluetooth timeout"); }
    }
    return op.GetResults();
}

//==============================================================================
PanelLink::PanelLink() : juce::Thread ("Studio LED panel") {}
PanelLink::~PanelLink() { signalThreadShouldExit(); notify(); stopThread (6000); }

void PanelLink::setEnabled (bool e) { enabled = e; notify(); }
void PanelLink::setFrame (const Frame& f) { const juce::ScopedLock l (lock); frame = f; }
Frame PanelLink::current() const { const juce::ScopedLock l (lock); return frame; }
std::vector<PanelLink::Device> PanelLink::devices() const { const juce::ScopedLock l (lock); return found; }
juce::String PanelLink::lastError() const { const juce::ScopedLock l (lock); return error; }
void PanelLink::setError (const juce::String& e) { const juce::ScopedLock l (lock); error = e; }

void PanelLink::run()
{
    winrt::init_apartment (winrt::apartment_type::multi_threaded);
    {
        // The panel accepts one connection: this keeps two plugins, or plugin and app, from fighting over it.
        winrt::handle owner (CreateMutexW (nullptr, FALSE, L"Local\\StudioLEDPanel"));

        while (! threadShouldExit())
        {
            if (! enabled) { state = PanelStatus::off; wait (200); continue; }

            const auto got = WaitForSingleObject (owner.get(), 0);
            if (got != WAIT_OBJECT_0 && got != WAIT_ABANDONED) { state = PanelStatus::busy; wait (700); continue; }

            int pause = 0;
            try
            {
                Device d;
                if (scan (d)) session (d);
                else pause = 1000;
            }
            catch (const Cancelled&) {}
            catch (const winrt::hresult_error& e) { setError (juce::String (e.message().c_str()).trim()); state = PanelStatus::retrying; pause = 1500; }
            catch (const std::exception& e)       { setError (e.what()); state = PanelStatus::retrying; pause = 1500; }
            ReleaseMutex (owner.get());
            if (pause > 0 && ! stopping()) wait (pause);
        }
    }
    winrt::uninit_apartment();
}

bool PanelLink::scan (Device& result)
{
    state = PanelStatus::scanning;
    struct Seen { std::mutex m; std::vector<Device> list; };
    auto seen = std::make_shared<Seen>();

    adv::BluetoothLEAdvertisementWatcher watcher;
    watcher.ScanningMode (adv::BluetoothLEScanningMode::Active);
    const auto token = watcher.Received ([seen] (auto&&, const adv::BluetoothLEAdvertisementReceivedEventArgs& a)
    {
        const juce::String name (a.Advertisement().LocalName().c_str());
        if (! name.toUpperCase().startsWith ("LED_BLE_")) return;
        const std::lock_guard<std::mutex> l (seen->m);
        for (auto& d : seen->list) if (d.address == a.BluetoothAddress()) return;
        seen->list.push_back ({ name, a.BluetoothAddress(), (int) a.BluetoothAddressType() });
    });
    watcher.Start();

    const auto start = GetTickCount64();
    ULONGLONG first = 0;
    const auto wanted = preferred.load();
    bool radioOff = false, hit = false;
    std::vector<Device> list;
    while (! stopping() && GetTickCount64() - start < 6000)
    {
        wait (60);
        if (watcher.Status() == adv::BluetoothLEAdvertisementWatcherStatus::Aborted) { radioOff = true; break; }
        { const std::lock_guard<std::mutex> l (seen->m); list = seen->list; }
        for (auto& d : list) if (wanted != 0 && d.address == wanted) { result = d; hit = true; }
        if (hit) break;
        if (! list.empty() && first == 0) first = GetTickCount64();
        if (wanted == 0 && first != 0 && GetTickCount64() - first > 1500) break;   // time for a second panel to show up
    }
    watcher.Received (token);
    if (! radioOff) watcher.Stop();
    if (stopping()) throw Cancelled();

    if (! hit || list.size() > 1) { const juce::ScopedLock l (lock); if (! list.empty()) found = list; }
    if (radioOff) { state = PanelStatus::noBluetooth; return false; }
    if (hit) return true;
    // Without a confirmed panel nothing connects by itself: it could belong to a neighbour.
    state = wanted == 0 && ! list.empty() ? PanelStatus::chooseOne : PanelStatus::notFound;
    return false;
}

void PanelLink::session (const Device& d)
{
    state = PanelStatus::connecting;
    const auto stop = [this] { return stopping(); };
    const auto never = [] { return false; };

    struct Ack { std::mutex m; std::condition_variable cv; std::uint8_t want[2] {}; bool got = false; };
    auto ack = std::make_shared<Ack>();

    bt::BluetoothLEDevice device { nullptr };
    gatt::GattSession link { nullptr };
    gatt::GattCharacteristic out { nullptr }, in { nullptr };
    std::vector<gatt::GattDeviceService> services;
    winrt::event_token token {};

    // Windows keeps the connection open until every object is closed.
    struct AtExit { std::function<void()> f; ~AtExit() { try { f(); } catch (...) {} } } cleanup { [&]
    {
        if (in && token) in.ValueChanged (token);
        for (auto& s : services) s.Close();
        if (link) link.Close();
        if (device) device.Close();
    } };

    device = await (bt::BluetoothLEDevice::FromBluetoothAddressAsync (d.address, (bt::BluetoothAddressType) d.kind), 8000, stop);
    if (! device) throw std::runtime_error ("Panel not reachable");
    link = await (gatt::GattSession::FromDeviceIdAsync (device.BluetoothDeviceId()), 5000, stop);
    link.MaintainConnection (true);

    // Windows 11 can shorten the radio interval, which makes the picture smoother. Older versions skip it.
    bt::BluetoothLEPreferredConnectionParametersRequest fast { nullptr };
    try { fast = device.RequestPreferredConnectionParameters (bt::BluetoothLEPreferredConnectionParameters::ThroughputOptimized()); }
    catch (const winrt::hresult_error&) {}

    const auto all = await (device.GetGattServicesAsync (bt::BluetoothCacheMode::Uncached), 10000, stop);
    if (all.Status() != gatt::GattCommunicationStatus::Success) throw std::runtime_error ("Panel did not answer");
    for (const auto& s : all.Services()) services.push_back (s);
    for (const auto& s : services)
    {
        const auto r = await (s.GetCharacteristicsAsync (bt::BluetoothCacheMode::Uncached), 5000, stop);
        if (r.Status() != gatt::GattCommunicationStatus::Success) continue;
        for (const auto& c : r.Characteristics())
        {
            if (c.Uuid() == shortUuid (0xfa02)) out = c;
            if (c.Uuid() == shortUuid (0xfa03)) in = c;
        }
    }
    if (! out || ! in) throw std::runtime_error ("Not a supported panel");

    token = in.ValueChanged ([ack] (auto&&, const gatt::GattValueChangedEventArgs& a)
    {
        const auto b = a.CharacteristicValue();
        if (! b || b.Length() < 4) return;
        const std::lock_guard<std::mutex> l (ack->m);
        if (b.data()[2] == ack->want[0] && b.data()[3] == ack->want[1]) { ack->got = true; ack->cv.notify_all(); }
    });
    const auto sub = await (in.WriteClientCharacteristicConfigurationDescriptorAsync (
                                gatt::GattClientCharacteristicConfigurationDescriptorValue::Notify), 5000, stop);
    if (sub != gatt::GattCommunicationStatus::Success) throw std::runtime_error ("Panel refused notifications");

    // Every message is confirmed by the panel, which also sets the pace.
    auto send = [&] (const std::vector<std::uint8_t>& p, auto stopNow)
    {
        { const std::lock_guard<std::mutex> l (ack->m); ack->want[0] = p[2]; ack->want[1] = p[3]; ack->got = false; }
        const auto part = (size_t) juce::jlimit (20, 509, (int) link.MaxPduSize() - 3);
        for (size_t i = 0; i < p.size(); i += part)
        {
            const auto n = (std::uint32_t) juce::jmin (part, p.size() - i);
            streams::DataWriter w;
            w.WriteBytes (winrt::array_view<const std::uint8_t> (p.data() + i, p.data() + i + n));
            const auto r = await (out.WriteValueAsync (w.DetachBuffer(), gatt::GattWriteOption::WriteWithoutResponse), 2000, stopNow);
            if (r != gatt::GattCommunicationStatus::Success) throw std::runtime_error ("Panel write failed");
        }
        std::unique_lock<std::mutex> l (ack->m);
        if (! ack->cv.wait_for (l, std::chrono::milliseconds (1500), [&] { return ack->got; }))
            throw std::runtime_error ("Panel did not confirm");
    };

    send ({ 0x08, 0x00, 0x01, 0x80, 0x0e, 0x06, 0x32, 0x00 }, stop);
    send ({ 0x04, 0x00, 0x05, 0x80 }, stop);
    state = PanelStatus::connected;
    setError ({});

    bool any = false;
    Frame last;
    while (! stopping() && device.ConnectionStatus() == bt::BluetoothConnectionStatus::Connected)
    {
        const auto f = current();
        if (! any || ! (f == last))
        {
            send (makePacket (f), never);                  // never cut a picture in half
            last = f;
            any = true;
            ++sent;
        }
        wait (8);
    }
    if (stopping()) send (makePacket ({}), never);          // leave the panel dark
    else throw std::runtime_error ("Panel disconnected");
}
} // namespace led
