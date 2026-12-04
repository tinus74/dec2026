#include <Arduino.h>
#include <Wire.h>

const uint8_t PCF8575_ADDRESS = 0x20;
const uint8_t INTERRUPT_PIN = 2;
const uint16_t BUTTON_MASK = 0x0001;
const unsigned long DEBOUNCE_MS = 30;

volatile bool interruptPending = false;
bool buttonPressed = false;
bool candidateButtonPressed = false;
unsigned long candidateChangedAt = 0;
unsigned long buttonPressCount = 0;

void onPcf8575Interrupt()
{
    interruptPending = true;
}

bool readPcf8575(uint16_t &portState)
{
    Wire.requestFrom(PCF8575_ADDRESS, static_cast<uint8_t>(2));
    if (Wire.available() < 2)
    {
        return false;
    }

    const uint8_t lowByte = Wire.read();
    const uint8_t highByte = Wire.read();
    portState = static_cast<uint16_t>(lowByte) |
                (static_cast<uint16_t>(highByte) << 8);
    return true;
}

void setup()
{
    Serial.begin(9600);
    delay(2000);
    Serial.println("Starting PCF8575 button monitor");
    Wire.begin();

    Wire.beginTransmission(PCF8575_ADDRESS);
    Wire.write(0xFF);
    Wire.write(0xFF);
    if (Wire.endTransmission() != 0)
    {
        Serial.println("PCF8575 not found at address 0x20");
        while (true)
        {
        }
    }

    uint16_t portState;
    if (!readPcf8575(portState))
    {
        Serial.println("Failed to read the PCF8575");
        while (true)
        {
        }
    }
    buttonPressed = (portState & BUTTON_MASK) == 0;
    candidateButtonPressed = buttonPressed;
    candidateChangedAt = millis();

    pinMode(INTERRUPT_PIN, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(INTERRUPT_PIN), onPcf8575Interrupt, FALLING);

    if (digitalRead(INTERRUPT_PIN) == LOW)
    {
        interruptPending = true;
    }

    Serial.println("PCF8575 ready; press the P00 button");
}

void updateButtonPressCount()
{
    if (candidateButtonPressed != buttonPressed &&
        millis() - candidateChangedAt >= DEBOUNCE_MS)
    {
        buttonPressed = candidateButtonPressed;
        if (buttonPressed)
        {
            ++buttonPressCount;
            Serial.print("Button press count: ");
            Serial.println(buttonPressCount);
        }
    }
}

void loop()
{
    updateButtonPressCount();

    noInterrupts();
    const bool shouldRead = interruptPending;
    interruptPending = false;
    interrupts();

    if (!shouldRead)
    {
        return;
    }

    uint16_t portState;
    if (!readPcf8575(portState))
    {
        Serial.println("Failed to read the PCF8575");
        delay(100);
        if (digitalRead(INTERRUPT_PIN) == LOW)
        {
            noInterrupts();
            interruptPending = true;
            interrupts();
        }
        return;
    }

    const bool isPressed = (portState & BUTTON_MASK) == 0;
    if (isPressed != candidateButtonPressed)
    {
        candidateButtonPressed = isPressed;
        candidateChangedAt = millis();
    }
    updateButtonPressCount();
}
