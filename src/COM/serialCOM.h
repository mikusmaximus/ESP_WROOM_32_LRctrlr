#pragma once

namespace SerialProtocol
{
    // Initialize the internal serial parser.
    // Serial.begin() is still handled by main.cpp.
    void initialize();

    // Process any serial data currently available.
    // This function is non-blocking.
    void update();

    // Transmit one temperature telemetry message.
    void sendTelemetry(
        float temperature,
        float gradient,
        bool calibrated
    );
}