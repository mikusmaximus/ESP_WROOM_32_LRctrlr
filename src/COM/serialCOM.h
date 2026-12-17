#pragma once

namespace SerialProtocol
{
    using EnableRequestHandler = bool (*)();

    void initialize();
    void update();

    void sendTelemetry(
        float temperature,
        float gradient,
        bool calibrated,
        bool opaPresent,
        bool faultLatched,
        bool faultActive,
        bool opaEnabled
    );

    void setDACFaultLock(bool locked);

    // Register the main-controller function that validates and performs
    // an explicit OPA462 enable/re-enable request.
    void setEnableRequestHandler(EnableRequestHandler handler);
}
