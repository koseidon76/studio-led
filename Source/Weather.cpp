#include "Weather.h"

namespace led
{
static Sky skyOf (int code, bool day, double wind = 0)     // WMO weather codes
{
    if (code >= 95) return Sky::storm;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return Sky::snow;
    if (code >= 51) return Sky::rain;
    if (code == 45 || code == 48) return Sky::fog;
    if (wind >= 40) return Sky::wind;
    if (code == 3) return Sky::cloud;
    if (! day) return Sky::night;
    return code == 2 ? Sky::partly : Sky::sun;
}

std::optional<Weather> parseForecast (const juce::String& json)
{
    const auto all = juce::JSON::parse (json);
    const auto now = all["current"], hourly = all["hourly"], daily = all["daily"];
    auto has = [] (const juce::var& v, std::initializer_list<const char*> names, int size)
    { for (auto* n : names) if (v[n].size() < size) return false; return true; };
    Weather w;
    if (now.getDynamicObject() == nullptr || now["temperature_2m"].isVoid() || now["weather_code"].isVoid()
        || ! has (hourly, { "time", "temperature_2m", "weather_code", "is_day" }, (int) w.hours.size() + 1)
        || ! has (daily, { "time", "temperature_2m_max", "weather_code" }, (int) w.days.size())) return {};

    w.known = true;
    w.temperature = juce::roundToInt ((double) now["temperature_2m"]);
    w.sky = skyOf (now["weather_code"], (int) now["is_day"] != 0, now["wind_speed_10m"]);
    for (int i = 0; i < (int) w.hours.size(); ++i)         // the first one is the current hour
        w.hours[(size_t) i] = { hourly["time"][i + 1].toString().substring (11, 13).getIntValue(), juce::roundToInt ((double) hourly["temperature_2m"][i + 1]),
                                skyOf (hourly["weather_code"][i + 1], (int) hourly["is_day"][i + 1] != 0) };
    for (int i = 0; i < (int) w.days.size(); ++i)
    {
        const auto d = daily["time"][i].toString();
        const juce::Time noon (d.substring (0, 4).getIntValue(), d.substring (5, 7).getIntValue() - 1, d.substring (8, 10).getIntValue(), 12, 0);
        w.days[(size_t) i] = { noon.getDayOfWeek(), juce::roundToInt ((double) daily["temperature_2m_max"][i]), skyOf (daily["weather_code"][i], true) };
    }
    return w;
}

Place parsePlace (const juce::String& json, const juce::String& wanted)
{
    const auto answer = juce::JSON::parse (json);
    Place p;
    p.understood = answer.getDynamicObject() != nullptr && ! answer.hasProperty ("error");
    const auto results = answer["results"];                // an unknown city has none at all
    for (int i = 0; i < results.size(); ++i)
    {
        const auto r = results[i];
        const auto country = r["country"].toString();
        if (! r["latitude"].isDouble() && ! r["latitude"].isInt()) continue;
        if (r["feature_code"].toString().isNotEmpty() && ! r["feature_code"].toString().startsWith ("PPL")) continue;   // a country, a mountain...
        if (wanted.isNotEmpty() && ! country.equalsIgnoreCase (wanted) && ! r["country_code"].toString().equalsIgnoreCase (wanted)
            && ! r["admin1"].toString().equalsIgnoreCase (wanted)) continue;
        p.exists = true;
        p.latitude = r["latitude"];
        p.longitude = r["longitude"];
        p.people = r["population"];
        p.name = r["name"].toString() + (country.isEmpty() ? "" : ", " + country);
        break;
    }
    return p;
}

//==============================================================================
WeatherService::~WeatherService()
{
    signalThreadShouldExit();
    notify();
    { const juce::ScopedLock l (streamLock); if (stream != nullptr) stream->cancel(); }
    stopThread (8000);
}

void WeatherService::setCity (const juce::String& name, const juce::String& lang)
{
    {
        const juce::ScopedLock l (lock);
        city = name.trim();
        language = lang;
        found.clear();
        weather = {};
        state = city.isEmpty() ? Status::noCity : Status::loading;
    }
    changed = true;
    notify();
}

void WeatherService::setWanted (bool on)
{
    if (wanted.exchange (on) == on || ! on) return;
    if (! isThreadRunning()) startThread (juce::Thread::Priority::low);
    notify();
}

std::optional<juce::String> WeatherService::read (const juce::URL& url)
{
    juce::WebInputStream s (url, false);
    s.withConnectionTimeout (6000);
    { const juce::ScopedLock l (streamLock); if (threadShouldExit()) return {}; stream = &s; }
    const bool ok = s.connect (nullptr) && s.getStatusCode() == 200;
    juce::String text;
    if (ok) text = s.readEntireStreamAsString();
    { const juce::ScopedLock l (streamLock); stream = nullptr; }
    if (! ok || threadShouldExit()) return {};
    return text;
}

void WeatherService::run()
{
    double latitude = 0, longitude = 0, next = 0, good = -1e12;
    bool located = false;
    int failures = 0;
    while (! threadShouldExit())
    {
        if (changed.exchange (false)) { located = false; next = 0; good = -1e12; failures = 0; }
        const double now = juce::Time::getMillisecondCounterHiRes();
        const bool idle = ! wanted || state == Status::noCity || (state == Status::notFound && ! changed);
        if (idle || now < next) { wait (idle ? 1000 : (int) juce::jlimit (50.0, 1000.0, next - now)); continue; }

        juce::String name, lang;
        { const juce::ScopedLock l (lock); name = city; lang = language; }
        bool unknown = false;
        if (! located)
        {
            // Names depend on the language: "Milano" in English is a village in Texas. So ask in the
            // language of the window and in the one of Windows, and keep the larger city.
            juce::StringArray languages { lang, juce::SystemStats::getUserLanguage().substring (0, 2).toLowerCase() };
            languages.removeDuplicates (true);
            Place best;
            int answers = 0;
            for (auto& l : languages)
                if (const auto text = read (juce::URL ("https://geocoding-api.open-meteo.com/v1/search").withParameter ("name", name.upToFirstOccurrenceOf (",", false, false).trim())
                                                .withParameter ("count", "10").withParameter ("language", l).withParameter ("format", "json")))
                {
                    const auto place = parsePlace (*text, name.fromFirstOccurrenceOf (",", false, false).trim());
                    if (place.understood) ++answers;
                    if (place.exists && (! best.exists || place.people > best.people)) best = place;
                }
            unknown = ! best.exists && answers == languages.size();
            if (best.exists)
            {
                latitude = best.latitude;
                longitude = best.longitude;
                located = true;
                const juce::ScopedLock l (lock);
                if (! changed) found = best.name;
            }
        }
        std::optional<Weather> w;
        if (located)
            if (const auto text = read (juce::URL ("https://api.open-meteo.com/v1/forecast").withParameter ("latitude", juce::String (latitude, 2))
                                            .withParameter ("longitude", juce::String (longitude, 2)).withParameter ("current", "temperature_2m,weather_code,is_day,wind_speed_10m")
                                            .withParameter ("hourly", "temperature_2m,weather_code,is_day").withParameter ("daily", "weather_code,temperature_2m_max")
                                            .withParameter ("timezone", "auto").withParameter ("forecast_days", "7").withParameter ("forecast_hours", "7")))
                w = parseForecast (*text);

        const juce::ScopedLock l (lock);
        if (changed) continue;                             // another city in the meantime
        const double after = juce::Time::getMillisecondCounterHiRes();
        if (w)            { weather = *w; state = Status::ready; good = after; failures = 0; next = after + 20 * 60000; }
        else if (unknown) { state = Status::notFound; }
        else
        {
            next = after + 60000.0 * juce::jmin (10, 1 << juce::jmin (4, failures++));
            if (after - good > 3 * 3600000.0) { weather = {}; state = Status::offline; }   // old news is no news
        }
    }
}
} // namespace led
