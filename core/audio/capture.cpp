#include "core/audio/capture.h"
#include "core/audio/capture_backends.h"

namespace audio {

std::vector<CaptureDeviceInfo> enumerate_capture_devices()
{
    return detail::platform_devices();
}

std::unique_ptr<CaptureBackend> make_capture(const CaptureDeviceInfo & dev)
{
    return detail::platform_capture(dev);
}

} // namespace audio
