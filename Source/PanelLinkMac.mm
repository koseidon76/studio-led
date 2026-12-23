// The Mac side of PanelLink, with CoreBluetooth. Same steps, messages and timings as PanelLink.cpp.
#import <CoreBluetooth/CoreBluetooth.h>
#include "PanelLink.h"
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

// macOS hides Bluetooth addresses and gives each panel an identifier that is stable on this Mac.
static std::uint64_t shortId (NSUUID* u)
{
    uuid_t b;
    [u getUUIDBytes: b];
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | b[i];
    return v == 0 ? 1 : v;                                 // 0 means "not chosen yet"
}

//==============================================================================
// All callbacks arrive on one private queue. Everything the panel thread reads is behind "m".
@interface StudioLEDRadio : NSObject <CBCentralManagerDelegate, CBPeripheralDelegate>
{
@public
    std::mutex m;
    std::condition_variable cv;
    CBManagerState power;
    std::vector<led::PanelLink::Device> list;
    NSMutableDictionary<NSNumber*, CBPeripheral*>* seen;
    CBPeripheral* panel;
    CBCharacteristic* output;
    CBCharacteristic* input;
    NSUInteger servicesLeft;
    bool connected, searched, listening, failed, got;
    std::uint8_t want[2];
    dispatch_queue_t queue;
    CBCentralManager* central;
}
@end

@implementation StudioLEDRadio
- (instancetype) init
{
    if ((self = [super init]))
    {
        power = CBManagerStateUnknown;
        seen = [NSMutableDictionary new];
        queue = dispatch_queue_create ("com.johnconsalvo.studioled.panel", DISPATCH_QUEUE_SERIAL);
        central = [[CBCentralManager alloc] initWithDelegate: self queue: queue options: @{ CBCentralManagerOptionShowPowerAlertKey: @NO }];
    }
    return self;
}

- (void) centralManagerDidUpdateState: (CBCentralManager*) c
{
    const std::lock_guard<std::mutex> l (m);
    power = c.state;
    if (power != CBManagerStatePoweredOn) connected = false;
    cv.notify_all();
}

- (void) centralManager: (CBCentralManager*) c didDiscoverPeripheral: (CBPeripheral*) p
      advertisementData: (NSDictionary<NSString*, id>*) data RSSI: (NSNumber*) rssi
{
    juce::ignoreUnused (c, rssi);
    NSString* label = data[CBAdvertisementDataLocalNameKey];
    if (label == nil) label = p.name;
    if (label == nil || ! [label.uppercaseString hasPrefix: @"LED_BLE_"]) return;
    const auto id = shortId (p.identifier);
    const std::lock_guard<std::mutex> l (m);
    seen[@(id)] = p;
    for (auto& d : list) if (d.address == id) return;
    list.push_back ({ juce::String::fromUTF8 (label.UTF8String), id, 0 });
}

- (void) centralManager: (CBCentralManager*) c didConnectPeripheral: (CBPeripheral*) p
{
    juce::ignoreUnused (c);
    const std::lock_guard<std::mutex> l (m);
    if (p != panel) return;
    connected = true;
    cv.notify_all();
}

- (void) centralManager: (CBCentralManager*) c didFailToConnectPeripheral: (CBPeripheral*) p error: (NSError*) e
{
    juce::ignoreUnused (c, e);
    [self lost: p];
}

- (void) centralManager: (CBCentralManager*) c didDisconnectPeripheral: (CBPeripheral*) p error: (NSError*) e
{
    juce::ignoreUnused (c, e);
    [self lost: p];
}

- (void) lost: (CBPeripheral*) p
{
    const std::lock_guard<std::mutex> l (m);
    if (p != panel) return;
    connected = false;
    failed = true;
    cv.notify_all();
}

- (void) peripheral: (CBPeripheral*) p didDiscoverServices: (NSError*) e
{
    const std::lock_guard<std::mutex> l (m);
    if (p != panel) return;
    servicesLeft = p.services.count;
    if (e != nil) failed = true;
    if (servicesLeft == 0) searched = true;
    for (CBService* s in p.services) [p discoverCharacteristics: nil forService: s];
    cv.notify_all();
}

- (void) peripheral: (CBPeripheral*) p didDiscoverCharacteristicsForService: (CBService*) s error: (NSError*) e
{
    juce::ignoreUnused (e);
    const std::lock_guard<std::mutex> l (m);
    if (p != panel) return;
    for (CBCharacteristic* c in s.characteristics)
    {
        if ([c.UUID isEqual: [CBUUID UUIDWithString: @"FA02"]]) output = c;
        if ([c.UUID isEqual: [CBUUID UUIDWithString: @"FA03"]]) input = c;
    }
    if (servicesLeft > 0 && --servicesLeft == 0) searched = true;
    cv.notify_all();
}

- (void) peripheral: (CBPeripheral*) p didUpdateNotificationStateForCharacteristic: (CBCharacteristic*) c error: (NSError*) e
{
    const std::lock_guard<std::mutex> l (m);
    if (p != panel || c != input) return;
    if (e != nil) failed = true;
    else listening = c.isNotifying;
    cv.notify_all();
}

- (void) peripheral: (CBPeripheral*) p didUpdateValueForCharacteristic: (CBCharacteristic*) c error: (NSError*) e
{
    NSData* d = c.value;
    const std::lock_guard<std::mutex> l (m);
    if (p != panel || c != input || e != nil || d.length < 4) return;
    const auto* b = static_cast<const std::uint8_t*> (d.bytes);
    if (b[2] == want[0] && b[3] == want[1]) { got = true; cv.notify_all(); }
}

- (void) peripheralIsReadyToSendWriteWithoutResponse: (CBPeripheral*) p
{
    juce::ignoreUnused (p);
    const std::lock_guard<std::mutex> l (m);
    cv.notify_all();
}
@end

namespace led
{
struct Cancelled {};

struct PanelLink::Native { StudioLEDRadio* radio = nil; };

// macOS closes the whole DAW if a plugin touches Bluetooth and the DAW does not declare that it uses it.
static bool hostMayUseBluetooth()
{
    return [NSBundle.mainBundle objectForInfoDictionaryKey: @"NSBluetoothAlwaysUsageDescription"] != nil;
}

// Waits until "ready" is true. "ready" is called with the lock held.
template <typename Ready, typename Stop>
static void await (StudioLEDRadio* r, int timeoutMs, Stop stop, const char* late, Ready ready)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (timeoutMs);
    std::unique_lock<std::mutex> l (r->m);
    while (! ready())
    {
        if (stop()) throw Cancelled();
        if (r->failed || r->power != CBManagerStatePoweredOn) throw std::runtime_error ("Panel disconnected");
        if (std::chrono::steady_clock::now() > end) throw std::runtime_error (late);
        r->cv.wait_for (l, std::chrono::milliseconds (30));
    }
}

// The panel accepts one connection: this keeps two plugins, or plugin and app, from fighting over it.
// flock, because unlike the other file locks it also works between two plugins in the same DAW.
struct Owner
{
    Owner() : file (open ([NSTemporaryDirectory() stringByAppendingPathComponent: @"StudioLEDPanel.lock"].fileSystemRepresentation,
                          O_CREAT | O_RDWR | O_CLOEXEC, 0600)) {}
    ~Owner() { if (file >= 0) close (file); }
    bool take() const { return file < 0 || flock (file, LOCK_EX | LOCK_NB) == 0; }
    void release() const { if (file >= 0) flock (file, LOCK_UN); }
    const int file;
};

//==============================================================================
PanelLink::PanelLink() : juce::Thread ("Studio LED panel"), native (std::make_unique<Native>()) {}
PanelLink::~PanelLink() { signalThreadShouldExit(); notify(); stopThread (6000); }

void PanelLink::run()
{
    const Owner owner;
    while (! threadShouldExit())
    {
        @autoreleasepool
        {
            if (! enabled) { state = PanelStatus::off; wait (200); continue; }
            if (! hostMayUseBluetooth()) { state = PanelStatus::hostBlocked; wait (700); continue; }
            if (! owner.take()) { state = PanelStatus::busy; wait (700); continue; }

            int pause = 0;
            try
            {
                if (native->radio == nil) native->radio = [StudioLEDRadio new];     // the first time macOS asks the user
                Device d;
                if (scan (d)) session (d);
                else pause = 1000;
            }
            catch (const Cancelled&) {}
            catch (const std::exception& e) { setError (e.what()); state = PanelStatus::retrying; pause = 1500; }
            owner.release();
            if (pause > 0 && ! stopping()) wait (pause);
        }
    }
    if (native->radio != nil) native->radio->central.delegate = nil;
    native->radio = nil;
}

bool PanelLink::scan (Device& result)
{
    auto* r = native->radio;
    state = PanelStatus::scanning;

    // "Unknown" lasts a moment at the start, and as long as the permission question is open.
    const auto power = [r] { const std::lock_guard<std::mutex> l (r->m); return r->power; };
    while (! stopping() && (power() == CBManagerStateUnknown || power() == CBManagerStateResetting)) wait (60);
    if (stopping()) throw Cancelled();
    if (power() == CBManagerStateUnauthorized) { state = PanelStatus::notAllowed; return false; }
    if (power() != CBManagerStatePoweredOn) { state = PanelStatus::noBluetooth; return false; }

    { const std::lock_guard<std::mutex> l (r->m); r->list.clear(); [r->seen removeAllObjects]; }
    [r->central scanForPeripheralsWithServices: nil options: nil];

    const auto start = juce::Time::getMillisecondCounterHiRes();
    double first = 0;
    const auto wanted = preferred.load();
    bool radioOff = false, hit = false;
    std::vector<Device> list;
    while (! stopping() && juce::Time::getMillisecondCounterHiRes() - start < 6000)
    {
        wait (60);
        if (power() != CBManagerStatePoweredOn) { radioOff = true; break; }
        { const std::lock_guard<std::mutex> l (r->m); list = r->list; }
        for (auto& d : list) if (wanted != 0 && d.address == wanted) { result = d; hit = true; }
        if (hit) break;
        const auto now = juce::Time::getMillisecondCounterHiRes();
        if (! list.empty() && first == 0) first = now;
        if (wanted == 0 && first != 0 && now - first > 1500) break;     // time for a second panel to show up
    }
    if (! radioOff) [r->central stopScan];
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
    auto* r = native->radio;
    const auto stop = [this] { return stopping(); };
    const auto never = [] { return false; };

    CBPeripheral* p = nil;
    {
        const std::lock_guard<std::mutex> l (r->m);
        p = r->seen[@(d.address)];
        r->panel = p;
        r->output = r->input = nil;
        r->servicesLeft = 0;
        r->connected = r->searched = r->listening = r->failed = r->got = false;
    }
    if (p == nil) throw std::runtime_error ("Panel not reachable");
    p.delegate = r;

    struct AtExit
    {
        StudioLEDRadio* r;
        CBPeripheral* p;
        ~AtExit()
        {
            { const std::lock_guard<std::mutex> l (r->m); r->panel = nil; }
            p.delegate = nil;
            if (r->central.state == CBManagerStatePoweredOn) [r->central cancelPeripheralConnection: p];
        }
    } cleanup { r, p };

    [r->central connectPeripheral: p options: nil];
    await (r, 8000, stop, "Panel not reachable", [r] { return r->connected; });
    [p discoverServices: nil];
    await (r, 10000, stop, "Panel did not answer", [r] { return r->searched; });

    CBCharacteristic *out = nil, *in = nil;
    { const std::lock_guard<std::mutex> l (r->m); out = r->output; in = r->input; }
    if (out == nil || in == nil) throw std::runtime_error ("Not a supported panel");
    [p setNotifyValue: YES forCharacteristic: in];
    await (r, 5000, stop, "Panel refused notifications", [r] { return r->listening; });

    // Every message is confirmed by the panel, which also sets the pace.
    auto send = [&] (const std::vector<std::uint8_t>& bytes, auto stopNow)
    {
        { const std::lock_guard<std::mutex> l (r->m); r->want[0] = bytes[2]; r->want[1] = bytes[3]; r->got = false; }
        const auto part = (size_t) juce::jlimit (20, 509, (int) [p maximumWriteValueLengthForType: CBCharacteristicWriteWithoutResponse]);
        for (size_t i = 0; i < bytes.size(); i += part)
        {
            await (r, 2000, stopNow, "Panel write failed", [p] { return (bool) p.canSendWriteWithoutResponse; });
            [p writeValue: [NSData dataWithBytes: bytes.data() + i length: juce::jmin (part, bytes.size() - i)]
                forCharacteristic: out type: CBCharacteristicWriteWithoutResponse];
        }
        await (r, 1500, never, "Panel did not confirm", [r] { return r->got; });
    };

    send ({ 0x08, 0x00, 0x01, 0x80, 0x0e, 0x06, 0x32, 0x00 }, stop);
    send ({ 0x04, 0x00, 0x05, 0x80 }, stop);
    state = PanelStatus::connected;
    setError ({});

    const auto alive = [r] { const std::lock_guard<std::mutex> l (r->m); return r->connected; };
    bool any = false;
    Frame last;
    while (! stopping() && alive())
    {
        @autoreleasepool
        {
            const auto f = current();
            if (! any || ! (f == last))
            {
                send (makePacket (f), never);              // never cut a picture in half
                last = f;
                any = true;
                ++sent;
            }
        }
        wait (8);
    }
    if (stopping()) send (makePacket ({}), never);          // leave the panel dark
    else throw std::runtime_error ("Panel disconnected");
}
} // namespace led
