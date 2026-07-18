#include <Arduino.h>
#include <Adafruit_GFX.h>
#include "display_bsp.h"
#include <Wire.h>
#include <WiFi.h>
#include "time.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include "font.h"
#include "orbfont.h"
#include "secfont.h"

// --- WI-FI CONFIGURATION (REPLACE WITH YOUR OWN CREDENTIALS) ---
const char* ssid     = "WfiName";     
const char* password = "Password"; 


// --- LISBON TIME CONFIGURATION ---
const char* ntpServer = "pool.ntp.org";
const long  gmtOffset_sec = 0;           // Lisbon standard time is UTC+0
const int   daylightOffset_sec = 3600;   // 1 hour (3600 seconds) offset during Summer Time (WEST)

const int BAT_ADC_PIN = 4; // GPIO4

static const uint8_t SHTC3_ADDR = 0x70;
static const int W = 400;
static const int H = 300;

DisplayPort RlcdPort(12, 11, 5, 40, 41, W, H);
GFXcanvas1 canvas(W, H);
float t = 0.0, h = 0.0;  // Temperature and humidity readings

float v_bat = 0;

// ---------- OpenWeather ----------
const char* apiKey = "Your OpenWatherAPIKey";
const char* city = "YourCity";

String weatherDay[3];
String weatherIcon[3];

float tempMin[3];
float tempMax[3];

unsigned long lastWeatherUpdate = 0;

// --- SOFTWARE RTC & DATE VARIABLES ---
int sec  = 0;
int minn = 40;
int hr   = 10;
int day  = 17;
int mth  = 7;
int yr   = 2026;
int wday = 5;

// ==========================================
// SEITEN- & INTERAKTIVE BUTTON-STEUERUNG
// ==========================================
// 0 = Kalender, 1 = Dashboard (Uhr), 2 = Wettervorhersage
int currentPage = 1;       // Startseite ist das Dashboard (Wert 1)
const int totalPages = 3;  

const int BTN_LEFT  = 18;  // Physisch LINKS von vorne (KEY-Taste auf GPIO 18)
const int BTN_RIGHT = 17;   // Physisch RECHTS von vorne (BOOT-Taste auf GPIO 0)

unsigned long lastButtonPress = 0;
const unsigned long debounceDelay = 200;
bool btn_left_pressed  = false;
bool btn_right_pressed = false;

unsigned long lastTickTime = 0;
int lastDrawnSecond = -1; 

const char* daysOfWeek[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
const char* monthsOfYear[] = {"", "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};

void draw(); // Vorwärtsdeklaration für handleButtons

uint8_t crc8(const uint8_t *data, int len) {
  uint8_t crc = 0xFF;
  for (int i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

bool shtc3_cmd(uint16_t cmd) {
  Wire.beginTransmission(SHTC3_ADDR);
  Wire.write((uint8_t)(cmd >> 8));
  Wire.write((uint8_t)(cmd & 0xFF));
  return Wire.endTransmission() == 0;
}

bool shtc3_read(float &tempC, float &rh) {
  if (!shtc3_cmd(0x3517)) return false;
  delay(1);
  if (!shtc3_cmd(0x7866)) return false;
  delay(20);

  Wire.requestFrom((int)SHTC3_ADDR, 6);
  if (Wire.available() != 6) return false;

  uint8_t d[6];
  for (int i = 0; i < 6; i++) d[i] = Wire.read();

  if (crc8(&d[0], 2) != d[2]) return false;
  if (crc8(&d[3], 2) != d[5]) return false;

  uint16_t tRaw  = (uint16_t)d[0] << 8 | d[1];
  uint16_t rhRaw = (uint16_t)d[3] << 8 | d[4];

  tempC = -45.0f + 175.0f * (float)tRaw / 65535.0f;
  rh    = 100.0f * (float)rhRaw / 65535.0f;

  shtc3_cmd(0xB098);
  return true;
}

void pushCanvasToRLCD(bool invert = false) {

  uint8_t *buf = canvas.getBuffer();
  const int bytesPerRow = (W + 7) / 8;

  for (int y = 0; y < H; y++) {

    if ((y & 3) == 0) {
      yield();
    }

    uint8_t *row = buf + y * bytesPerRow;

    for (int bx = 0; bx < bytesPerRow; bx++) {

      if ((bx & 3) == 0) {
        yield();
      }

      uint8_t v = row[bx];

      if (invert)
        v ^= 0xFF;


      int x0 = bx * 8;

      for (int bit = 0; bit < 8; bit++) {

        int x = x0 + bit;

        if (x >= W)
          break;


        bool on = v & (0x80 >> bit);

        RlcdPort.RLCD_SetPixel(
          (uint16_t)x,
          (uint16_t)y,
          on ? ColorBlack : ColorWhite
        );
      }
    }
  }


  Serial.println("Before RLCD_Display");

  yield();

  RlcdPort.RLCD_Display();

  yield();

  Serial.println("After RLCD_Display");
}

void getWeather()
{
    WiFi.mode(WIFI_STA);

    if (WiFi.status() != WL_CONNECTED)
    {
        WiFi.begin(ssid, password);

        while (WiFi.status() != WL_CONNECTED)
        {
            delay(500);
        }
    }

    HTTPClient http;

    String url =
      "https://api.openweathermap.org/data/2.5/forecast?q=" +
      String(city) +
      "&units=metric&appid=" +
      String(apiKey);

    http.begin(url);

    int code = http.GET();

    Serial.print("HTTP status: ");
    Serial.println(code);

    if(code == 200)
    {
        DynamicJsonDocument doc(60000);

        deserializeJson(doc, http.getString());

        for(int i=0;i<3;i++)
        {
        JsonObject item = doc["list"][i*8];

        tempMin[i]=item["main"]["temp_min"];
        tempMax[i]=item["main"]["temp_max"];

        weatherIcon[i]=item["weather"][0]["main"].as<String>();
        weatherDay[i]=item["dt_txt"].as<String>();

        Serial.print("DAY ");
        Serial.println(i);

        Serial.print("DATE: ");
        Serial.println(weatherDay[i]);

        Serial.print("MIN: ");
        Serial.println(tempMin[i]);

        Serial.print("MAX: ");
        Serial.println(tempMax[i]);

        Serial.print("ICON: ");
        Serial.println(weatherIcon[i]);
      }
    }

    http.end();

    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
}

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.print("Reset reason: ");
  Serial.println(esp_reset_reason());

  // Beide Tasten als Eingang schalten
  pinMode(BTN_LEFT,  INPUT_PULLUP);
  pinMode(BTN_RIGHT, INPUT_PULLUP);

  analogReadResolution(12);
  analogSetPinAttenuation(BAT_ADC_PIN, ADC_11db);

  Wire.begin(13, 14);
  RlcdPort.RLCD_Init();

  Serial.print("Connecting to Wi-Fi");
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 12) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nConnected! Syncing NTP...");
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
    
    struct tm timeinfo;
    if (getLocalTime(&timeinfo)) {
      hr   = timeinfo.tm_hour;
      minn = timeinfo.tm_min;
      sec  = timeinfo.tm_sec;
      day  = timeinfo.tm_mday;
      mth  = timeinfo.tm_mon + 1;
      yr   = timeinfo.tm_year + 1900;
      wday = timeinfo.tm_wday; 
    }
    

  }

  shtc3_read(t, h);
  int raw = analogRead(BAT_ADC_PIN);
  float v_adc = (raw / 4095.0f) * 3.3f;  
  v_bat = v_adc * 3.0f * 1.079;

  lastTickTime = millis();

Serial.println("SETUP DONE");
getWeather();

Serial.println("WEATHER DONE");
}

int batteryToSegments(float vbat) {
  if (vbat >= 4.0) return 5;
  if (vbat >= 3.90) return 4;
  if (vbat >= 3.80) return 3;
  if (vbat >= 3.65) return 2;
  if (vbat >= 3.50) return 1;
  return 0;
}

// ==========================================
// ENGINE: ZWEI-BUTTON-STEUERUNG (LINKS / RECHTS)
// ==========================================
void handleButtons() {
  unsigned long now = millis();
  if (now - lastButtonPress < debounceDelay) return; 

  // Linker Button (KEY) -> Blättert ZURÜCK
  if (digitalRead(BTN_LEFT) == LOW && !btn_left_pressed) {
    btn_left_pressed = true; 
    lastButtonPress = now;
    currentPage = (currentPage - 1 + totalPages) % totalPages; 
    draw(); 
  } else if (digitalRead(BTN_LEFT) == HIGH) {
    btn_left_pressed = false; 
  }

  // Rechter Button (BOOT) -> Blättert VORWÄRTS
  if (digitalRead(BTN_RIGHT) == LOW && !btn_right_pressed) {
    btn_right_pressed = true; 
    lastButtonPress = now;
    currentPage = (currentPage + 1) % totalPages; 
    draw(); 
  } else if (digitalRead(BTN_RIGHT) == HIGH) {
    btn_right_pressed = false; 
  }
}

// ==========================================
// SEITE 0: DER PERFEKTE WANDKALENDER (GRAFISCH OPTIMIERT)
// ==========================================
void drawCalendarPage() {
  canvas.fillScreen(0); 
  int cornerRadius = 12;

  // 1. OBERER BALKEN (Bleibt wie er ist)
  canvas.fillRoundRect(15, 15, 370, 45, cornerRadius, 1);
  canvas.setFont(&Orbitron_Medium_19);
  canvas.setTextColor(0); 
  
  canvas.setCursor(30, 45);
  canvas.print(monthsOfYear[mth]);
  
  canvas.setCursor(315, 45);
  canvas.print(yr);

  // Gitter-Geometrie (Exakt an den 370px breiten Header angepasst)
  int startX = 15;            // Startet exakt bündig mit dem Header
  int startY = 60;            // Dockt direkt an die Unterkante des Headers an
  int gridWidth = 370;        // Genauso breit wie der Header
  
  int colWidth = 52;          // 52 * 7 = 364 (die restlichen 6 Pixel verteilen sich)
  int rowHeight = 35;         // Angenehme Höhe für 6 Reihen (1 Header + 5 Wochen)
  int gridHeight = 6 * rowHeight; // Nur noch 6 Reihen insgesamt!

  canvas.setTextColor(1);    // Ab hier schwarzer Text

  // 2. AUSSENRAHMEN MIT ABRUNDUNG (Schließt perfekt an den Balken an)
  canvas.drawRoundRect(startX, startY, gridWidth, gridHeight, cornerRadius, 1);
  canvas.drawRoundRect(startX + 1, startY + 1, gridWidth - 2, gridHeight - 2, cornerRadius - 1, 1); // Dickere Außenkante

  // Inneres Gitternetz zeichnen
  // Vertikale Linien (Spaltenbegrenzungen innen)
  for (int c = 1; c < 7; c++) {
    int xPos = startX + (c * colWidth) + (c * 6 / 7); // Ausgleich für Pixel-Reste
    canvas.drawFastVLine(xPos, startY, gridHeight, 1);
  }
  // Horizontale Linien (Zeilenbegrenzungen innen)
  for (int r = 1; r < 6; r++) {
    canvas.drawFastHLine(startX, startY + (r * rowHeight), gridWidth, 1);
  }

  // 3. WOCHENTAGE IM HEADER-SLOT
  canvas.setFont(&Orbitron_Medium_15);
  const char* wochentage[] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
  for(int i = 0; i < 7; i++) {
    int cx = startX + (i * colWidth) + (i * 6 / 7);
    // Zentriert im Header-Feld platziert
    canvas.setCursor(cx + 12, startY + 23);
    canvas.print(wochentage[i]);
  }

  // 4. TAGE BERECHNEN UND EINTRAGEN
  int currentDay = 1;
  
  int adjustment = (14 - mth) / 12;
  int yCalc = yr - adjustment;
  int mCalc = mth + 12 * adjustment - 2;
  int dCalc = (1 + yCalc + yCalc/4 - yCalc/100 + yCalc/400 + (31*mCalc)/12) % 7;
  
  int startCol = (dCalc == 0) ? 6 : dCalc - 1;

  int daysInMonth = 30;
  if (mth == 1 || mth == 3 || mth == 5 || mth == 7 || mth == 8 || mth == 10 || mth == 12) {
    daysInMonth = 31;
  } else if (mth == 2) {
    daysInMonth = ((yr % 4 == 0 && yr % 100 != 0) || (yr % 400 == 0)) ? 29 : 28;
  }

  for (int row = 0; row < 5; row++) { // Nur noch 5 Wochenreihen nötig
    for (int col = 0; col < 7; col++) {
      if (row == 0 && col < startCol) continue;
      if (currentDay > daysInMonth) break;

      // Exakte Zellen-Koordinaten bestimmen
      int cx = startX + (col * colWidth) + (col * 6 / 7);
      int cy = startY + ((row + 1) * rowHeight);

      // Text-Offsets zur perfekten Zentrierung in der Zelle
      int textX = cx + (currentDay < 10 ? 19 : 13);
      int textY = cy + 23;

      if (currentDay == day) {
        // Kasten stark verkleinert (Zelle ist ca. 52x35, Kasten jetzt 40x25), damit er nirgends aneckt
        int boxW = colWidth - 12;
        int boxH = rowHeight - 10;
        int boxX = cx + 6;
        int boxY = cy + 5;

        canvas.fillRoundRect(boxX, boxY, boxW, boxH, 5, 1); 
        canvas.setTextColor(0); // Invertiert für "Heute"
        canvas.setCursor(textX, textY);
        canvas.print(currentDay);
        canvas.setTextColor(1); 
      } else {
        canvas.setCursor(textX, textY);
        canvas.print(currentDay);
      }
      currentDay++;
    }
  }
  pushCanvasToRLCD(false);
}

// ==========================================
// SEITE 2: WETTERVORHERSAGE (OPTIMIERT)
// ==========================================
void drawWeatherForecast() {
  canvas.fillScreen(0); 
  int cornerRadius = 12;

  canvas.fillRoundRect(15, 15, 370, 45, cornerRadius, 1);
  canvas.setFont(&Orbitron_Medium_19);
  canvas.setTextColor(0); 
  canvas.setCursor(30, 45);
  canvas.print("FORECAST LISBON");

  int cardW = 116;          
  int cardH = 210;          
  int cardY = 75;           
  int gap = 11;             
  int startX = 15;          

  canvas.setTextColor(1);   

  int forecastDays = 3;

  for (int i = 0; i < forecastDays; i++) {
    int cx = startX + i * (cardW + gap);
    
    // Schön dicke Kachel-Ränder (3 Linien ineinander verschachtelt)
    canvas.drawRoundRect(cx, cardY, cardW, cardH, 10, 1);
    canvas.drawRoundRect(cx + 1, cardY + 1, cardW - 2, cardH - 2, 9, 1);
    canvas.drawRoundRect(cx + 2, cardY + 2, cardW - 4, cardH - 4, 8, 1);

    canvas.setFont(&Orbitron_Medium_15);
    
    // Wochentage leicht fett gezeichnet (Doppel-Print-Schatten-Effekt)
    int dayX = cx + 15;

    String date = weatherDay[i];
    String shortDate = date.substring(8,10) + "." + date.substring(5,7);

    canvas.setCursor(dayX, cardY + 25);
    canvas.print(shortDate);

    canvas.setCursor(dayX + 1, cardY + 25);
    canvas.print(shortDate);

    int iconCX = cx + (cardW / 2);
    int iconCY = cardY + 80;

    // --- Wetter-Symbole ---
    String icon = weatherIcon[i];

    if (icon == "Rain") {

      int wx = iconCX - 15;
      int wy = iconCY;

      canvas.fillCircle(wx + 10, wy - 8, 10, 1);
      canvas.fillCircle(wx + 20, wy, 8, 1);
      canvas.fillCircle(wx, wy, 7, 1);
      canvas.fillRect(wx, wy - 2, 21, 10, 1);

      canvas.drawLine(wx + 5, wy + 12, wx + 2, wy + 18, 1);
      canvas.drawLine(wx + 12, wy + 12, wx + 9, wy + 18, 1);
      canvas.drawLine(wx + 19, wy + 12, wx + 16, wy + 18, 1);

    }

    else if (icon == "Clouds") {

      canvas.fillCircle(iconCX - 8, iconCY, 10, 1);
      canvas.fillCircle(iconCX + 5, iconCY - 5, 12, 1);
      canvas.fillCircle(iconCX + 15, iconCY + 2, 8, 1);
      canvas.fillRect(iconCX - 15, iconCY, 35, 12, 1);

    }

    else if (icon == "Clear") {

      canvas.drawCircle(iconCX, iconCY, 14, 1);

      for (int r = 0; r < 8; r++) {

        float angle = r * 3.14159f / 4.0f;

        int x1 = iconCX + (int)(18 * cosf(angle));
        int y1 = iconCY + (int)(18 * sinf(angle));

        int x2 = iconCX + (int)(24 * cosf(angle));
        int y2 = iconCY + (int)(24 * sinf(angle));

        canvas.drawLine(x1,y1,x2,y2,1);
        }
      }
    

    // --- Sauberes Temperaturformat: Min / Max (Fett gerendert) ---
    int tempX = cx + 14;
    int tempY = cardY + 155;

    char tempStr[20];
    sprintf(tempStr, "%.0f / %.0f*C", tempMin[i], tempMax[i]);

    canvas.setCursor(tempX, tempY);
    canvas.print(tempStr);

    // Fetter-Druck-Überlagerung
    canvas.setCursor(tempX + 1, tempY);
    canvas.print(tempStr);
    
    // --- Zustandstext ---
    int textY = cardY + 192;

    canvas.setCursor(cx + 22, textY);

    if(weatherIcon[i] == "Rain")
    {
      canvas.print("RAIN");
    }
    else if(weatherIcon[i] == "Clouds")
    {
      canvas.print("CLOUDY");
    }
    else if(weatherIcon[i] == "Clear")
    {
      canvas.print("CLEAR");
    }
    else
    {
      canvas.print(weatherIcon[i]);
    }


  }
  Serial.println("DRAW WEATHER");
  Serial.println(tempMin[0]);
  Serial.println(tempMax[0]);
  Serial.println(tempMin[1]);
  Serial.println(tempMax[1]);
  
  pushCanvasToRLCD(false);
}

// ==========================================
// SEITEN 1: CENTRAL DASHBOARD (UHRZEIT)
// ==========================================
void drawDashboardPage() {
  float tempOffset = 2.1; 
  canvas.fillScreen(0); 
  int cornerRadius = 12; 

  canvas.fillRoundRect(15, 15, 370, 60, cornerRadius, 1); 
  canvas.setFont(&Orbitron_Medium_22);
  canvas.setTextColor(0); 
  
  char dateStr[32];
  sprintf(dateStr, "%s, %02d.%02d.%04d", daysOfWeek[wday], day, mth, yr);
  canvas.setCursor(25, 54); 
  canvas.print(dateStr);

  canvas.drawRect(320, 33, 45, 24, 0); 
  canvas.fillRect(365, 39, 4, 12, 0);  
  for(int i = 0; i < batteryToSegments(v_bat); i++) {
    canvas.fillRect(324 + (i * 8), 37, 5, 16, 0);
  }

  int flapW = 180; 
  int flapH = 135;
  int flapY = 90;  
  int flapGap = 10;
  int startX = 15; 

  int16_t x1, y1;
  uint16_t wText, hText;

  canvas.setFont(NULL); 
  canvas.setTextSize(10); 
  canvas.setTextColor(0); 

  canvas.fillRoundRect(startX, flapY, flapW, flapH, 10, 1);
  char hrStr[3];
  sprintf(hrStr, "%02d", hr);
  canvas.getTextBounds(hrStr, 0, 0, &x1, &y1, &wText, &hText);
  canvas.setCursor(startX + (flapW - wText) / 2, flapY + 32); 
  canvas.print(hrStr);

  int minX = startX + flapW + flapGap; 
  canvas.fillRoundRect(minX, flapY, flapW, flapH, 10, 1);
  char minStr[3];
  sprintf(minStr, "%02d", minn);
  canvas.getTextBounds(minStr, 0, 0, &x1, &y1, &wText, &hText);
  canvas.setCursor(minX + (flapW - wText) / 2, flapY + 32);
  canvas.print(minStr);

  canvas.fillRoundRect(15, 237, 370, 48, cornerRadius, 1);
  canvas.setTextSize(1); 
  canvas.setFont(&Orbitron_Medium_19); 
  canvas.setTextColor(0); 

  char tempValStr[32];
  sprintf(tempValStr, "TMP %.1f*C", t - tempOffset); 
  canvas.setCursor(35, 270); 
  canvas.print(tempValStr);

  char humValStr[32];
  sprintf(humValStr, "HUM %d%%", (int)round(h)); 
  canvas.setCursor(235, 270); 
  canvas.print(humValStr);

  pushCanvasToRLCD(false);
}

// ==========================================
// HAUPT-VERTEILER (DRAW-SWITCH)
// ==========================================
void draw() {
  switch (currentPage) {
    case 0: drawCalendarPage();    break; 
    case 1: drawDashboardPage();   break; 
    case 2: drawWeatherForecast(); break; 
  }
}

void loop() {
  handleButtons();

  // Software-RTC / Zeitberechnung (Jede Sekunde)
  unsigned long currentMillis = millis();
  if (currentMillis - lastTickTime >= 1000) {
    lastTickTime += 1000;
    sec++;
    if (sec >= 60) {
      sec = 0;
      minn++;
      
      if (currentPage == 1) { 
        draw();
      }

      if (minn >= 60) {
        minn = 0;
        hr++;
        if (hr >= 24) {
          hr = 0;
          wday++;
          if (wday > 6) wday = 0;
          day++;

          int daysInMonth = 30;
          if (mth == 1 || mth == 3 || mth == 5 || mth == 7 || mth == 8 || mth == 10 || mth == 12) {
            daysInMonth = 31;
          } else if (mth == 2) {
            daysInMonth = ((yr % 4 == 0 && yr % 100 != 0) || (yr % 400 == 0)) ? 29 : 28;
          }

          if (day > daysInMonth) { 
            day = 1;
            mth++;
            if (mth > 12) {
              mth = 1;
              yr++;
            }
          }
          draw(); 
        }
      }
    }
  }

  // Sensor- & Batterie-Messung (Alle 20 Sekunden im Hintergrund)
  if (sec == 0 || sec == 20 || sec == 40) {
    if (sec != lastDrawnSecond) {
      lastDrawnSecond = sec;

      shtc3_read(t, h);

      int raw = analogRead(BAT_ADC_PIN);
      float v_adc = (raw / 4095.0f) * 3.3f;  
      v_bat = v_adc * 3.0f * 1.079; 

      if (currentPage == 1) { 
        draw();
      }
    }
  }

  delay(10); 
}
