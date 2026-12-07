

/**************************************************************************
 WEATHER-AWARE POMODORO STUDY BUDDY

 Hardware: LILYGO ESP32 T-Display + Servo

 DISPLAY: 240 x 135, landscape, black and white

 BUTTONS:
 GPIO 0  = Start / Pause
 GPIO 35 = Short press: another activity; hold: reset current timer

 SERVO:
 Pencil = Study
 Coffee cup = Break

 TIMER:
 Study       = 25 minutes
 Short break = 5 minutes
 Long break  = 15 minutes after 4 study sessions

 APIS:
 Weather = Open-Meteo
 AI = Gemini through Cloudflare Worker
**************************************************************************/

#include "TFT_eSPI.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Arduino_JSON.h>
#include <ESP32Servo.h>

// ==================================================
// 1. WIFI SETTINGS
// ==================================================

const char* ssid = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";

// ==================================================
// 2. API URLS
// ==================================================

const char* weatherURL =
"https://api.open-meteo.com/v1/forecast?latitude=40.7128&longitude=-74.0060&current=temperature_2m,weather_code,wind_speed_10m&temperature_unit=celsius";

const char* workerURL =
"https://orange-pine-4418.mta2152.workers.dev/";

// ==================================================
// 3. BUTTONS
// ==================================================

#define BUTTON_LEFT 0
#define BUTTON_RIGHT 35

volatile bool leftButtonPressed = false;
bool rightRaw = HIGH;
bool rightStable = HIGH;
bool rightLongHandled = false;
unsigned long rightChangedAt = 0;
unsigned long rightDownAt = 0;
const unsigned long LONG_PRESS_TIME = 2000;

unsigned long lastLeftPress = 0;


const unsigned long DEBOUNCE_TIME = 250;

// ==================================================
// 4. DISPLAY
// ==================================================

TFT_eSPI tft = TFT_eSPI();

// ==================================================
// 5. SERVO
// ==================================================

#define SERVO_PIN 26

Servo studyServo;

// Calibrate these angles for your printed horn.
const int PENCIL_POSITION = 0;
const int COFFEE_POSITION = 180;

// ==================================================
// 6. TIMER SETTINGS
// ==================================================

const unsigned long STUDY_TIME =
 25UL * 60UL * 1000UL;

const unsigned long SHORT_BREAK =
 5UL * 60UL * 1000UL;

const unsigned long LONG_BREAK =
 15UL * 60UL * 1000UL;

enum TimerPhase {
 STUDY,
 SHORT_REST,
 LONG_REST
};

TimerPhase currentPhase = STUDY;

bool timerRunning = false;

unsigned long remainingTime = STUDY_TIME;

unsigned long lastTimerUpdate = 0;
unsigned long lastDisplayUpdate = 0;

int completedSessions = 0;

// ==================================================
// 7. WEATHER VARIABLES
// ==================================================

double temperature = 0;
double windSpeed = 0;

int weatherCode = 0;

String weatherDescription = "Unknown";

bool weatherAvailable = false;

// ==================================================
// 8. AI VARIABLES
// ==================================================

String activity = "";




bool recommendationAvailable = false;

// Store previous suggestions during current break
String previousActivities[4];

int activityCount = 0;

// One automatic recommendation + three alternatives
int alternativeCount = 0;

const int MAX_ALTERNATIVES = 3;

int currentBreakDuration = 0;

// ==================================================
// 9. FUNCTION DECLARATIONS
// ==================================================

void fetchWeather();

bool getRecommendation(int breakDuration);

void getAnotherActivity();

String getWeatherDescription(int code);

void displayTimer();

void updateTimer();

void startPauseTimer();

void beginBreak();

void finishBreak();

void showStudyMode();

void showBreakMode();

void pressedLeftButton();

void handleRightButton();
void resetCurrentTimer();
void updateCountdown();

void drawWrappedText(String message, int x, int y,
                    int maxChars, int maxLines);

// ==================================================
// 10. SETUP
// ==================================================

void setup() {

 Serial.begin(115200);

 // Initialize display
 tft.init();
 tft.setRotation(1);
 tft.fillScreen(TFT_BLACK);
 tft.setTextColor(TFT_WHITE, TFT_BLACK);
 tft.setTextWrap(false);

 // Initialize buttons
 pinMode(BUTTON_LEFT, INPUT_PULLUP);
 pinMode(BUTTON_RIGHT, INPUT_PULLUP);

 attachInterrupt(
   digitalPinToInterrupt(BUTTON_LEFT),
   pressedLeftButton,
   FALLING
 );



 // Initialize servo
 studyServo.setPeriodHertz(50);
 studyServo.attach(SERVO_PIN, 500, 2400);

 showStudyMode();

 // Connecting screen
 tft.setTextSize(2);
 tft.setCursor(10, 35);
 tft.println("STUDY BUDDY");

 tft.setTextSize(1);
 tft.setCursor(10, 65);
 tft.println("Connecting WiFi...");

 // Connect to WiFi
 WiFi.begin(ssid, password);

 unsigned long wifiStart = millis();

 while (
   WiFi.status() != WL_CONNECTED &&
   millis() - wifiStart < 20000
 ) {
   delay(500);
   Serial.println("Connecting to WiFi...");
 }

 if (WiFi.status() == WL_CONNECTED) {

   Serial.println("WiFi connected!");

   Serial.println(WiFi.localIP());

   fetchWeather();

 } else {

   Serial.println("WiFi connection failed!");

 }

 displayTimer();
}

// ==================================================
// 11. SERVO FUNCTIONS
// ==================================================

void showStudyMode() {

 studyServo.write(PENCIL_POSITION);

 Serial.println("Pencil position: STUDY");
}

void showBreakMode() {

 studyServo.write(COFFEE_POSITION);

 Serial.println("Coffee position: BREAK");
}

// ==================================================
// 12. WEATHER CODE TRANSLATION
// ==================================================

String getWeatherDescription(int code) {

 if (code == 0) return "Clear";

 if (code == 1) return "Mainly clear";

 if (code == 2) return "Partly cloudy";

 if (code == 3) return "Overcast";

 if (code == 45 || code == 48)
   return "Foggy";

 if (code >= 51 && code <= 57)
   return "Drizzle";

 if (code >= 61 && code <= 67)
   return "Rainy";

 if (code >= 71 && code <= 77)
   return "Snowy";

 if (code >= 80 && code <= 82)
   return "Rain showers";

 if (code >= 85 && code <= 86)
   return "Snow showers";

 if (code >= 95 && code <= 99)
   return "Thunderstorms";

 return "Unknown";
}

// ==================================================
// 13. FETCH WEATHER
// ==================================================

void fetchWeather() {

 if (WiFi.status() != WL_CONNECTED) {

   Serial.println("WiFi not connected");

   weatherAvailable = false;

   return;
 }

 WiFiClientSecure client;
 client.setInsecure();

 HTTPClient http;

 http.begin(client, weatherURL);

 int responseCode = http.GET();

 if (responseCode == 200) {

   String response = http.getString();

   Serial.println("Weather response:");
   Serial.println(response);

   JSONVar weatherData = JSON.parse(response);

   if (JSON.typeof(weatherData) == "undefined") {

     Serial.println("Weather parsing failed!");

     weatherAvailable = false;

     http.end();

     return;
   }

   JSONVar current = weatherData["current"];

   temperature =
     (double)current["temperature_2m"];

   weatherCode =
     (int)current["weather_code"];

   windSpeed =
     (double)current["wind_speed_10m"];

   weatherDescription =
     getWeatherDescription(weatherCode);

   weatherAvailable = true;

   Serial.println("Weather:");
   Serial.println(weatherDescription);
   Serial.println(temperature);

 } else {

   Serial.print("Weather HTTP error: ");
   Serial.println(responseCode);

   weatherAvailable = false;
 }

 http.end();
}

// ==================================================
// 14. GET AI RECOMMENDATION
// ==================================================

bool getRecommendation(int breakDuration) {

 if (
   WiFi.status() != WL_CONNECTED ||
   !weatherAvailable
 ) {

   Serial.println("Weather or WiFi unavailable");

   return false;
 }

 WiFiClientSecure client;
 client.setInsecure();

 HTTPClient http;

 http.begin(client, workerURL);

 http.addHeader(
   "Content-Type",
   "application/json"
 );

 // Create JSON request
 JSONVar requestData;

 requestData["weather"] = weatherDescription;

 requestData["temperature"] = temperature;

 requestData["break_duration"] = breakDuration;

 // Include previous recommendations
 JSONVar previousJSON = JSON.parse("[]");

 for (int i = 0; i < activityCount; i++) {

   previousJSON[i] = previousActivities[i];

 }

 requestData["previous_activities"] = previousJSON;

 String jsonData = JSON.stringify(requestData);

 Serial.println("Sending request to Gemini:");
 Serial.println(jsonData);

 // Send POST request
 int responseCode = http.POST(jsonData);

 if (responseCode == 200) {

   String response = http.getString();

   Serial.println("AI response:");
   Serial.println(response);

   JSONVar responseJSON = JSON.parse(response);

   if (JSON.typeof(responseJSON) == "undefined") {

     Serial.println("AI JSON parsing failed!");

     http.end();

     return false;
   }

       if (JSON.typeof(responseJSON["activity"]) != "string") {
      http.end();
      return false;
    }
    String newActivity = (const char*)responseJSON["activity"];
    newActivity.trim();
    if (newActivity.length() == 0 || newActivity.length() > 18 || activityCount >= 4) {
      http.end();
      return false;
    }

// Save recommendation history
   previousActivities[activityCount] = newActivity;

   activityCount++;

   // Update displayed recommendation
   activity = newActivity;

   recommendationAvailable = true;

   Serial.println("New activity:");
   Serial.println(activity);


   http.end();

   displayTimer();

   return true;

 } else {

   Serial.print("AI HTTP error: ");
   Serial.println(responseCode);

   String errorResponse = http.getString();

   Serial.println(errorResponse);

   http.end();

   return false;
 }
}

// ==================================================
// 15. REQUEST ANOTHER ACTIVITY
// ==================================================

void getAnotherActivity() {

 // Only available during breaks
 if (currentPhase == STUDY) {
   return;
 }

 if (remainingTime < 1000) {
   return;
 }

 // Check alternative limit
 if (alternativeCount >= MAX_ALTERNATIVES) {

   Serial.println("Maximum alternatives reached!");

   displayTimer();

   return;
 }

 Serial.println("Requesting another activity...");

 // Only count successful requests
 if (getRecommendation(currentBreakDuration)) {

   alternativeCount++;

   Serial.println("Alternatives used:");
   Serial.println(alternativeCount);

   displayTimer();

 } else {

   Serial.println("Could not get another activity.");

 }
}

// ==================================================
// 16. TEXT WRAPPING HELPER
// ==================================================

void drawWrappedText(
 String message,
 int x,
 int y,
 int maxChars,
 int maxLines
) {

 int position = 0;
 int lines = 0;

 while (
   position < message.length() &&
   lines < maxLines
 ) {

   int end = position + maxChars;

   if (end >= message.length()) {
     end = message.length();
   } else {

     int space = message.lastIndexOf(' ', end);

     if (space > position) {
       end = space;
     }
   }

   String line = message.substring(position, end);

   line.trim();

   tft.setCursor(x, y + lines * 10);

   tft.print(line);

   position = end;

   while (
     position < message.length() &&
     message.charAt(position) == ' '
   ) {
     position++;
   }

   lines++;
 }
}

// ==================================================
// 17. DISPLAY
// ==================================================

void updateCountdown() {
  unsigned long totalSeconds = (remainingTime + 999) / 1000;
  char countdown[12];
  snprintf(countdown, sizeof(countdown), "%02lu:%02lu", totalSeconds / 60, totalSeconds % 60);
  tft.setTextSize(4);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setCursor(60, 23);
  tft.print(countdown);
}

void displayTimer() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextWrap(false);
  tft.setTextSize(1);
  tft.setCursor(5, 5);
  if (currentPhase == STUDY) {
    tft.print("STUDY");
    tft.setCursor(165, 5);
    tft.print("SESSION ");
    tft.print((completedSessions % 4) + 1);
    tft.print("/4");
  } else {
    tft.print(currentPhase == SHORT_REST ? "SHORT BREAK" : "LONG BREAK");
    tft.setCursor(185, 5);
    tft.print(currentBreakDuration);
    tft.print(" MIN");
  }
  updateCountdown();
  tft.setTextSize(1);
  tft.setCursor(5, 60);
  tft.print(timerRunning ? "RUNNING" : "PAUSED");
  tft.drawLine(5, 73, 235, 73, TFT_WHITE);
  if (currentPhase == STUDY) {
    if (weatherAvailable) {
      tft.setTextSize(3);
      tft.setCursor(5, 80);
      tft.print(temperature, 1);
      tft.print(" C");
      tft.setTextSize(2);
      tft.setCursor(5, 111);
      tft.print(weatherDescription);
    } else {
      tft.setTextSize(1);
      tft.setCursor(5, 90);
      tft.print("Weather unavailable");
    }
  } else {
    tft.setTextSize(1);
    tft.setCursor(5, 80);
    tft.print("SUGGESTED ACTIVITY");
    tft.setTextSize(2);
    tft.setCursor(5, 93);
    tft.print(recommendationAvailable ? activity : String("No activity yet"));
    tft.setTextSize(1);
    tft.setCursor(5, 122);
    tft.print("Ideas left: ");
    tft.print(MAX_ALTERNATIVES - alternativeCount);
  }
}

// ==================================================
// 18. START / PAUSE TIMER
// ==================================================

void startPauseTimer() {

 timerRunning = !timerRunning;

 lastTimerUpdate = millis();

 Serial.println(
   timerRunning ? "Timer started" : "Timer paused"
 );

 displayTimer();
}

// ==================================================
// 19. BEGIN BREAK
// ==================================================

void beginBreak() {

 timerRunning = false;

 // Move servo to coffee cup
 showBreakMode();

 // Reset recommendation history
 activityCount = 0;

 alternativeCount = 0;

 for (int i = 0; i < 4; i++) {
   previousActivities[i] = "";
 }

 activity = "";

 recommendationAvailable = false;

 // Determine break duration
 if (completedSessions % 4 == 0) {

   currentPhase = LONG_REST;

   currentBreakDuration = 15;

   remainingTime = LONG_BREAK;

 } else {

   currentPhase = SHORT_REST;

   currentBreakDuration = 5;

   remainingTime = SHORT_BREAK;

 }

 Serial.println("Study completed!");
 Serial.println("Break started");

 // Start countdown BEFORE network requests
 timerRunning = true;

 lastTimerUpdate = millis();

 displayTimer();

 // Fetch weather and recommendation
 fetchWeather();

 getRecommendation(currentBreakDuration);

 displayTimer();
}

// ==================================================
// 20. FINISH BREAK
// ==================================================

void finishBreak() {

 timerRunning = false;

 // Return to study
 currentPhase = STUDY;

 remainingTime = STUDY_TIME;

 // Move servo to pencil
 showStudyMode();

 // Clear recommendation
 activity = "";

 recommendationAvailable = false;

 Serial.println("Break finished!");

 // Automatically start next study session
 timerRunning = true;

 lastTimerUpdate = millis();

 displayTimer();
}

// ==================================================
// 21. UPDATE TIMER
// ==================================================

void updateTimer() {

 if (!timerRunning) return;

 unsigned long currentTime = millis();

 unsigned long elapsed =
   currentTime - lastTimerUpdate;

 lastTimerUpdate = currentTime;

 // Check whether phase has ended
 if (elapsed >= remainingTime) {

   remainingTime = 0;

   timerRunning = false;

   if (currentPhase == STUDY) {

     completedSessions++;

     beginBreak();

   } else {

     finishBreak();

   }

   return;
 }

 // Update countdown
 remainingTime -= elapsed;

 // Refresh display once per second
 if (
   currentTime - lastDisplayUpdate >= 1000
 ) {

   lastDisplayUpdate = currentTime;

   updateCountdown();

 }
}

// ==================================================
// 22. BUTTON INTERRUPTS
// ==================================================

void IRAM_ATTR pressedLeftButton() {

 leftButtonPressed = true;

}

void resetCurrentTimer() {
  timerRunning = false;
  remainingTime = currentPhase == STUDY ? STUDY_TIME :
                  currentPhase == SHORT_REST ? SHORT_BREAK : LONG_BREAK;
  lastTimerUpdate = millis();
  lastDisplayUpdate = lastTimerUpdate;
  displayTimer();
}

void handleRightButton() {
  unsigned long now = millis();
  bool raw = digitalRead(BUTTON_RIGHT);
  if (raw != rightRaw) {
    rightRaw = raw;
    rightChangedAt = now;
  }
  if (raw != rightStable && now - rightChangedAt >= 30) {
    rightStable = raw;
    if (rightStable == LOW) {
      rightDownAt = now;
      rightLongHandled = false;
    } else if (!rightLongHandled) {
      if (now - rightDownAt >= LONG_PRESS_TIME) resetCurrentTimer();
      else getAnotherActivity();
    }
  }
  if (rightStable == LOW && raw == LOW && !rightLongHandled &&
      now - rightDownAt >= LONG_PRESS_TIME) {
    rightLongHandled = true;
    resetCurrentTimer();
  }
}

void loop() {
  updateTimer();
  unsigned long now = millis();
  if (leftButtonPressed) {
    leftButtonPressed = false;
    if (now - lastLeftPress >= DEBOUNCE_TIME) {
      lastLeftPress = now;
      startPauseTimer();
    }
  }
  handleRightButton();
}
