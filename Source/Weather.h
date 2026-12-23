#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <optional>

namespace led
{
enum class Sky { sun, night, partly, cloud, rain, storm, snow, fog, wind };

struct Weather
{
    struct Slot { int label = 0, temperature = 0; Sky sky = Sky::cloud; };   // label: hour, or weekday from Sunday = 0
    bool known = false;
    int temperature = 0;
    Sky sky = Sky::cloud;
    std::array<Slot, 6> hours {};
    std::array<Slot, 7> days {};
};
std::optional<Weather> parseForecast (const juce::String& json);

struct Place { bool understood = false, exists = false; double latitude = 0, longitude = 0, people = 0; juce::String name; };
Place parsePlace (const juce::String& json, const juce::String& country = {});   // country: also a region or a code like IT

// Asks Open-Meteo.com, only when the view is on the panel and the user has typed a city.
class WeatherService : private juce::Thread
{
public:
    enum class Status { noCity, loading, ready, notFound, offline };
    WeatherService() : juce::Thread ("Studio LED weather") {}
    ~WeatherService() override;
    void setCity (const juce::String& name, const juce::String& language);
    void setWanted (bool);
    Status status() const { return state; }
    juce::String place() const { const juce::ScopedLock l (lock); return found; }
    Weather latest() const { const juce::ScopedLock l (lock); return weather; }

private:
    void run() override;
    std::optional<juce::String> read (const juce::URL&);
    juce::CriticalSection lock, streamLock;
    juce::WebInputStream* stream = nullptr;
    juce::String city, language, found;
    Weather weather;
    std::atomic<bool> wanted { false }, changed { false };
    std::atomic<Status> state { Status::noCity };
};
} // namespace led
