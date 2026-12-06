#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <Wire.h>

const uint8_t LED_PIN = 6;
const uint8_t LED_COUNT = 16;
const unsigned long LED_INTERVAL_MS = 1000;
const uint8_t PCF8575_ADDRESS = 0x20;
const uint8_t INTERRUPT_PIN = 2;
const uint16_t BUTTON_MASK = 0x0001;
const unsigned long DEBOUNCE_MS = 30;

Adafruit_NeoPixel leds(LED_COUNT, LED_PIN, NEO_RGB + NEO_KHZ800);
volatile bool interruptPending = false;
bool buttonPressed = false;
bool candidateButtonPressed = false;
unsigned long candidateChangedAt = 0;
unsigned long buttonPressCount = 0;
unsigned long lastLedUpdate = 0;
uint8_t ledPosition = 0;
uint8_t ledColor = 0;

void showCurrentLed()
{
    leds.clear();
    if (ledColor == 0)
    {
        leds.setPixelColor(ledPosition, leds.Color(255, 0, 0));
    }
    else if (ledColor == 1)
    {
        leds.setPixelColor(ledPosition, leds.Color(0, 255, 0));
    }
    else
    {
        leds.setPixelColor(ledPosition, leds.Color(0, 0, 255));
    }
    leds.show();
}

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
    leds.begin();
    leds.setBrightness(50);
    showCurrentLed();
    lastLedUpdate = millis();

    delay(2000);
    Serial.println("Starting PCF8575 button monitor");
    Wire.begin();

    Wire.beginTransmission(PCF8575_ADDRESS);
    Wire.write(0xFF);
    Wire.write(0xFF);
    if (Wire.endTransmission() != 0)
    {
        Serial.println("PCF8575 not found at address 0x20");
        return;
    }

    uint16_t portState;
    if (!readPcf8575(portState))
    {
        Serial.println("Failed to read the PCF8575");
        return;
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
    if (millis() - lastLedUpdate >= LED_INTERVAL_MS)
    {
        lastLedUpdate += LED_INTERVAL_MS;
        ledPosition = (ledPosition + 1) % LED_COUNT;
        if (ledPosition == 0)
        {
            ledColor = (ledColor + 1) % 3;
        }
        showCurrentLed();
    }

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
