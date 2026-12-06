#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <Wire.h>

const uint8_t LED_PIN = 6;
const uint8_t LED_COUNT = 16;
const unsigned long LED_INTERVAL_MS = 1000;
const uint8_t PCF8575_ADDRESS = 0x20;
const uint8_t INTERRUPT_PIN = 2;
const unsigned long DEBOUNCE_MS = 30;
const uint8_t STARTUP_CHASE_LAPS = 3;
const unsigned long STARTUP_CHASE_DURATION_MS = 3000;
const unsigned long WIN_ANIMATION_DURATION_MS = 10000;
const uint8_t BUTTON_TO_LED[LED_COUNT] = {
    3, 2, 1, 0, 7, 6, 5, 4,
    11, 10, 9, 8, 15, 14, 13, 12};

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

uint8_t findMatchingSet(uint16_t buttons)
{
    for (uint8_t i = 0; i < 4; ++i)
    {
        if (SET_BUTTON_MASKS[i] == buttons)
        {
            return i;
        }
    }
    return 0xFF;
}

uint8_t findSetForButton(uint8_t buttonIndex)
{
    const uint16_t buttonMask = static_cast<uint16_t>(1) << buttonIndex;
    for (uint8_t i = 0; i < 4; ++i)
    {
        if ((SET_BUTTON_MASKS[i] & buttonMask) != 0)
        {
            return i;
        }
    }
    return 0xFF;
}

uint32_t getSetColor(uint8_t setIndex)
{
    switch (setIndex)
    {
    case 0:
        return leds.Color(180, 0, 255);
    case 1:
        return leds.Color(0, 0, 255);
    case 2:
        return leds.Color(0, 255, 0);
    default:
        return leds.Color(255, 255, 0);
    }
}

void renderLeds(uint16_t overrideButtons = 0,
                uint32_t overrideColor = 0,
                bool showSelection = true)
{
    for (uint8_t i = 0; i < LED_COUNT; ++i)
    {
        const uint16_t buttonMask = static_cast<uint16_t>(1) << i;
        uint32_t color = 0;

        if ((lockedButtons & buttonMask) != 0)
        {
            color = getSetColor(findSetForButton(i));
        }
        else if ((overrideButtons & buttonMask) != 0)
        {
            color = overrideColor;
        }
        else if (showSelection && (selectedButtons & buttonMask) != 0)
        {
            color = leds.Color(255, 255, 255);
        }

        leds.setPixelColor(BUTTON_TO_LED[i], color);
    }
    leds.show();
}

void playWinAnimation()
{
    const unsigned long startTime = millis();
    while (millis() - startTime < WIN_ANIMATION_DURATION_MS)
    {
        const unsigned long elapsed = millis() - startTime;
        const uint16_t hueOffset =
            static_cast<uint16_t>((elapsed * 65536UL) / 5000UL);

        for (uint8_t i = 0; i < LED_COUNT; ++i)
        {
            const uint16_t hue = static_cast<uint16_t>(
                hueOffset + (static_cast<uint32_t>(i) * 65536UL / LED_COUNT));
            leds.setPixelColor(i, leds.gamma32(leds.ColorHSV(hue)));
        }
        leds.show();
        delay(20);
    }

    renderLeds();
}

void syncButtonStates()
{
    uint16_t portState;
    if (!readPcf8575(portState))
    {
        Serial.println("Failed to read the PCF8575 after guess feedback");
        return;
    }

    const unsigned long now = millis();
    for (uint8_t i = 0; i < LED_COUNT; ++i)
    {
        const bool isPressed = (portState & (static_cast<uint16_t>(1) << i)) == 0;
        buttonPressed[i] = isPressed;
        candidateButtonPressed[i] = isPressed;
        candidateChangedAt[i] = now;
    }
}

uint8_t countSelectedButtons()
{
    uint8_t count = 0;
    for (uint8_t i = 0; i < LED_COUNT; ++i)
    {
        if ((selectedButtons & (static_cast<uint16_t>(1) << i)) != 0)
        {
            ++count;
        }
    }
    return count;
}

void blinkButtons(uint16_t buttons, uint32_t color)
{
    for (uint8_t blink = 0; blink < 3; ++blink)
    {
        renderLeds(buttons, color, false);
        delay(250);
        renderLeds(buttons, 0, false);
        delay(250);
    }
}

void handleButtonPress(uint8_t buttonIndex)
{
    const uint16_t buttonMask = static_cast<uint16_t>(1) << buttonIndex;
    const uint8_t ledIndex = BUTTON_TO_LED[buttonIndex];

    Serial.print("Button P");
    Serial.print(buttonIndex / 8);
    Serial.print(buttonIndex % 8);
    Serial.print(" pressed; LED ");
    Serial.print(ledIndex + 1);

    if (gameComplete)
    {
        Serial.println(" ignored; game complete");
        return;
    }
    if ((lockedButtons & buttonMask) != 0)
    {
        Serial.println(" is locked");
        return;
    }

    selectedButtons ^= buttonMask;
    Serial.println((selectedButtons & buttonMask) != 0
                       ? " selected"
                       : " deselected");
    renderLeds();

    if (countSelectedButtons() != 4)
    {
        return;
    }

    const uint8_t setIndex = findMatchingSet(selectedButtons);
    if (setIndex == 0xFF)
    {
        Serial.println("Incorrect set; blinking selected LEDs");
        const uint16_t incorrectGuess = selectedButtons;
        blinkButtons(incorrectGuess, leds.Color(255, 0, 0));
        selectedButtons = 0;
        renderLeds();
        syncButtonStates();
        return;
    }

    const uint16_t matchingButtons = selectedButtons;
    blinkButtons(matchingButtons, leds.Color(0, 255, 0));
    lockedButtons |= matchingButtons;
    selectedButtons = 0;
    ++foundSetCount;
    renderLeds();
    syncButtonStates();

    Serial.print("Set ");
    Serial.print(static_cast<char>('A' + setIndex));
    Serial.println(" found");

    if (foundSetCount == 4)
    {
        gameComplete = true;
        Serial.println("Game complete; all sets found");
        playWinAnimation();
    }
}

void updateButtonCandidates(uint16_t portState)
{
    const uint16_t pressedButtons = static_cast<uint16_t>(~portState);
    const unsigned long now = millis();

    for (uint8_t i = 0; i < LED_COUNT; ++i)
    {
        const bool isPressed = (pressedButtons & (static_cast<uint16_t>(1) << i)) != 0;
        if (isPressed != candidateButtonPressed[i])
        {
            candidateButtonPressed[i] = isPressed;
            candidateChangedAt[i] = now;
        }
    }
}

void updateButtons()
{
    const unsigned long now = millis();

    for (uint8_t i = 0; i < LED_COUNT; ++i)
    {
        if (candidateButtonPressed[i] != buttonPressed[i] &&
            now - candidateChangedAt[i] >= DEBOUNCE_MS)
        {
            buttonPressed[i] = candidateButtonPressed[i];
            if (buttonPressed[i])
            {
                handleButtonPress(i);
            }
        }
    }
}

void runStartupChase()
{
    const unsigned long stepDelay =
        STARTUP_CHASE_DURATION_MS / (LED_COUNT * STARTUP_CHASE_LAPS);
    for (uint8_t step = 0; step < LED_COUNT * STARTUP_CHASE_LAPS; ++step)
    {
        leds.clear();
        leds.setPixelColor(step % LED_COUNT, leds.Color(255, 255, 255));
        leds.show();
        delay(stepDelay);
    }

    leds.clear();
    leds.show();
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

    const unsigned long now = millis();
    for (uint8_t i = 0; i < LED_COUNT; ++i)
    {
        const bool isPressed = (portState & (static_cast<uint16_t>(1) << i)) == 0;
        buttonPressed[i] = isPressed;
        candidateButtonPressed[i] = isPressed;
        candidateChangedAt[i] = now;
    }

    pinMode(INTERRUPT_PIN, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(INTERRUPT_PIN), onPcf8575Interrupt, FALLING);

    if (digitalRead(INTERRUPT_PIN) == LOW)
    {
        interruptPending = true;
    }

    Serial.println("PCF8575 ready; select four buttons for a set");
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

    updateButtonCandidates(portState);
    updateButtons();
}
