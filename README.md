# ESP32-S3-RLCD-4.2
Custom, battery-powered smart dashboard for ESP32-S3 and 4.2" RLCD"
ESP32 Smart Dashboard

A custom, battery-powered dashboard for ESP32-S3 boards featuring a reflective LCD display. It provides a real-time calendar, a clock, local climate sensor data (temperature/humidity), and a 3-day weather forecast for Lisbon.

1.	Hardware Requirements

·	Board: ESP32-S3 development module.
·	Display: Waveshare reflective LCD display.
·	Sensor: SHTC3 temperature and humidity sensor (connected via I2C on GPIO 13/14).
·	Power: Battery connected to GPIO 4 for voltage monitoring.

2.	Software Requirements (Arduino IDE)

Ensure the following libraries are installed via the Library Manager (Sketch > Include Library > Manage Libraries):
·	Adafruit GFX Library
·	ArduinoJson (Version 7+ recommended)

3.	Configuration

Before uploading, customize the following settings in the .ino file:
·	Wi-Fi: Update ssid and password with your local network credentials.
·	OpenWeatherMap API:
·	Sign up at OpenWeatherMap.
·	Generate your personal API Key.
·	Replace the apiKey variable in the code with your key.

4.	Required Project Files

Ensure these files are located in the same folder as your .ino file to enable display and font functionality:
·	display_bsp.h & display_bsp.cpp (Display drivers)
·	font.h, orbfont.h, secfont.h (Typography files)

5.	Upload & Initialization

·	Connect your ESP32 board to your PC.
·	Select your Board (e.g., ESP32S3 Dev Module) and Port under Tools.
·	Click Upload.
·	Open the Serial Monitor (set to 115200 Baud) to view the initialization process and verify successful Wi-Fi connection and API responses.
