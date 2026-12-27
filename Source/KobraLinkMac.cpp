// The Mac app does not read printers yet, and its window does not offer the view.
#include "Printer.h"

namespace led
{
PrinterService::Status readKobra (const juce::String&, const std::function<bool()>&, const std::function<void (const PrintData&)>&) { return PrinterService::Status::notFound; }
} // namespace led
