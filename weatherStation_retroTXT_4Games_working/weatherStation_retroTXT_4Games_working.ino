#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <Fonts/Org_01.h>
#include "time.h"

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define SDA_PIN 8  
#define SCL_PIN 9
#define BTN_A 0
#define BTN_B 1
#define BUZZER_PIN 10 

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
Adafruit_BME280 bme; 
Preferences prefs;

enum State { WEATHER, GAME_SELECT, RACING, GALAXIAN, BREAKOUT, SNAKE };
State currentState = WEATHER;
int menuIdx = 0, weatherPage = 0, prevWeatherPage = 0, score = 0;
int hiRacing, hiGalaxian, hiBreakout, hiSnake;
float outTemp, outWind, outRain;
unsigned long lastWeatherUpdate = 0;

// Game Vars
int pX, eX, eY; 
float ballX, ballY, bDX, bDY; int padX; bool bricks[3][8]; 
int snX[20], snY[20], snLen, snDir, foodX, foodY; unsigned long lastSnakeMove = 0;
struct Enemy { float x, y, dx, dy; bool active; } fleet[5];
int shipX = 60, bullX, bullY = -1, alDir = 1;
unsigned long lastFire = 0, lastDiveTime = 0;
int starX[8], starY[8];

void playTone(int f, int d) { tone(BUZZER_PIN, f, d); }

void showCenteredText(String t, int s, int y = -1) {
  display.setTextSize(s);
  display.setTextColor(WHITE);
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(t, 0, 0, &x1, &y1, &w, &h);
  int px = (SCREEN_WIDTH - w) / 2;
  int py = (y == -1) ? (SCREEN_HEIGHT - h) / 2 : y;
  display.setCursor(px, py);
  display.print(t);
}

// Fixed Transition: Sliding software animation
void drawWeatherContent(int page) {
  display.setFont(&Org_01);
  struct tm ti; getLocalTime(&ti); 
  char tB[10], dB[20];
  strftime(tB, 10, "%I:%M", &ti);
  strftime(dB, 20, "%b %d %Y", &ti);

  switch(page) {
    case 0: showCenteredText(tB, 3, 25); showCenteredText(dB, 1, 45); break;
    case 1: showCenteredText("OUTSIDE", 1, 15); showCenteredText(String(outTemp,1)+" F", 2, 40); break;
    case 2: showCenteredText("INDOOR", 1, 15); showCenteredText(String(bme.readTemperature()*1.8+32,1)+" F", 2, 40); break;
    case 3: showCenteredText("RAIN", 1, 15); showCenteredText(String(outRain,2)+" IN", 2, 40); break;
    case 4: showCenteredText("WIND", 1, 15); showCenteredText(String(outWind,1)+" MPH", 2, 40); break;
  }
}

void drawWeather() {
  if (millis() - lastWeatherUpdate > 900000 || lastWeatherUpdate == 0) updateWeather();
  
  if (weatherPage != prevWeatherPage) {
    // Software Slide Animation
    for (int i = 0; i <= SCREEN_WIDTH; i += 16) {
      display.clearDisplay();
      // Draw current page sliding out to the left
      display.setCursor(-i, 0); 
      drawWeatherContent(prevWeatherPage);
      // Draw new page sliding in from the right
      display.setCursor(SCREEN_WIDTH - i, 0);
      drawWeatherContent(weatherPage);
      display.display();
    }
    prevWeatherPage = weatherPage;
  }

  display.clearDisplay();
  drawWeatherContent(weatherPage);
  display.display();
}

void checkHighScore() {
  int* hi; String key;
  if(currentState == RACING) { hi = &hiRacing; key = "hiR"; }
  else if(currentState == GALAXIAN) { hi = &hiGalaxian; key = "hiG"; }
  else if(currentState == BREAKOUT) { hi = &hiBreakout; key = "hiB"; }
  else { hi = &hiSnake; key = "hiS"; }
  
  if(score > *hi) { *hi = score; prefs.putInt(key.c_str(), *hi); }
  playTone(150, 400);
  display.clearDisplay();
  display.setFont(&Org_01);
  showCenteredText("GAME OVER", 2, 25);
  showCenteredText("SCORE: " + String(score), 1, 45);
  display.display();
  delay(2000);
  currentState = GAME_SELECT;
}

void resetGames() {
  score = 0; pX = 60; eY = -10; eX = random(10, 100);
  ballX = 64; ballY = 45; bDX = 1.5; bDY = -1.5; padX = 45;
  for(int r=0; r<3; r++) for(int c=0; c<8; c++) bricks[r][c] = true;
  snLen = 3; snX[0] = 64; snY[0] = 32; snDir = 1; foodX = random(10, 110); foodY = random(10, 50);
  for(int i=0; i<5; i++) fleet[i] = {(float)(10+i*22), 10.0, 0, 0, true};
}

// --- GAMES (Racing, Galaxian, Breakout, Snake) ---
void runRacing() {
  display.clearDisplay();
  if (digitalRead(BTN_A) == LOW) pX -= 3;
  if (digitalRead(BTN_B) == LOW) pX += 3;
  pX = constrain(pX, 0, 118); eY += 3;
  if (eY > 64) { eY = -10; eX = random(0, 110); score++; playTone(600, 10); }
  if (eY > 48 && eX < pX+10 && eX+10 > pX) checkHighScore();
  display.fillRect(pX, 55, 10, 8, WHITE); display.drawRect(eX, eY, 10, 8, WHITE);
  display.display();
}

void runGalaxian() {
  display.clearDisplay();
  for(int i=0; i<8; i++) {
    display.drawPixel(starX[i], starY[i], WHITE);
    starY[i] += 1; if(starY[i] > 64) starY[i] = 0;
  }
  if (digitalRead(BTN_A) == LOW) shipX = max(0, shipX - 3);
  if (digitalRead(BTN_B) == LOW) shipX = min(118, shipX + 3);
  if (bullY < 0 && millis() - lastFire > 350) { bullX = shipX + 5; bullY = 52; lastFire = millis(); playTone(900, 10); }
  if (bullY > 0) { bullY -= 5; display.drawFastVLine(bullX, bullY, 4, WHITE); if(bullY < 0) bullY = -1; }
  bool allDead = true;
  for (int i = 0; i < 5; i++) {
    if (fleet[i].active) {
      allDead = false;
      if (fleet[i].dy == 0) {
        fleet[i].x += (alDir * 0.8);
        if (fleet[i].x > 115 || fleet[i].x < 5) alDir *= -1;
      } else { fleet[i].y += fleet[i].dy; fleet[i].x += fleet[i].dx; }
      display.fillRect((int)fleet[i].x, (int)fleet[i].y, 8, 6, WHITE);
      if (bullY > 0 && bullX >= fleet[i].x && bullX <= fleet[i].x+8 && bullY >= fleet[i].y && bullY <= fleet[i].y+6) {
        fleet[i].active = false; bullY = -1; score += 50; playTone(400, 20);
      }
      if (fleet[i].y > 64) { fleet[i].y = 0; fleet[i].dy = 0; fleet[i].x = random(10, 110); }
      if (fleet[i].y > 50 && abs(fleet[i].x - shipX) < 10) checkHighScore(); 
    }
  }
  if (millis() - lastDiveTime > 1500) {
    int id = random(0, 5);
    if (fleet[id].active && fleet[id].dy == 0) { fleet[id].dy = 1.5; fleet[id].dx = (shipX - fleet[id].x) / 40.0; lastDiveTime = millis(); }
  }
  if (allDead) { for(int i=0; i<5; i++) fleet[i] = {(float)(10+i*22), 10.0, 0, 0, true}; }
  display.fillTriangle(shipX, 60, shipX+5, 52, shipX+10, 60, WHITE);
  display.display();
}

void runBreakout() {
  display.clearDisplay();
  if (digitalRead(BTN_A) == LOW) padX -= 4;
  if (digitalRead(BTN_B) == LOW) padX += 4;
  padX = constrain(padX, 0, 98); ballX += bDX; ballY += bDY;
  if (ballX <= 0 || ballX >= 127) { bDX *= -1; playTone(500, 5); }
  if (ballY <= 0) { bDY *= -1; playTone(500, 5); }
  for(int r=0; r<3; r++) for(int c=0; c<8; c++) {
    if(bricks[r][c]) {
      int bx = c*16, by = 10+(r*6); display.drawRect(bx, by, 14, 4, WHITE);
      if(ballX >= bx && ballX <= bx+14 && ballY >= by && ballY <= by+4) { bricks[r][c]=false; bDY*=-1; score+=5; playTone(900, 10); }
    }
  }
  if (ballY >= 58 && ballX >= padX && ballX <= padX + 30) { bDY *= -1; playTone(700, 10); }
  if (ballY > 64) checkHighScore();
  display.fillRect(padX, 60, 30, 3, WHITE); display.fillCircle(ballX, ballY, 2, WHITE);
  display.display();
}

void runSnake() {
  if (millis() - lastSnakeMove < 130) return;
  lastSnakeMove = millis();
  display.clearDisplay();
  for(int i=snLen-1; i>0; i--) { snX[i] = snX[i-1]; snY[i] = snY[i-1]; }
  if(snDir==0) snY[0]-=4; else if(snDir==1) snX[0]+=4; else if(snDir==2) snY[0]+=4; else if(snDir==3) snX[0]-=4;
  if(abs(snX[0]-foodX)<4 && abs(snY[0]-foodY)<4) { snLen=min(snLen+1,19); score+=10; foodX=random(4,120); foodY=random(4,60); playTone(1000,10); }
  if(snX[0]<0 || snX[0]>124 || snY[0]<0 || snY[0]>60) checkHighScore();
  display.fillRect(foodX, foodY, 3, 3, WHITE);
  for(int i=0; i<snLen; i++) display.fillRect(snX[i], snY[i], 4, 4, WHITE);
  display.display();
}

void updateWeather() {
  if (WiFi.status() != WL_CONNECTED) return;
  WiFiClientSecure client; client.setInsecure(); HTTPClient http;
  if (http.begin(client, "https://api.open-meteo.com/v1/forecast?latitude=41.2592&longitude=-80.472&current=temperature_2m,relative_humidity_2m,precipitation,weather_code,wind_speed_10m&timezone=America%2FNew_York&wind_speed_unit=mph&temperature_unit=fahrenheit&precipitation_unit=inch")) {
    if (http.GET() == 200) { JsonDocument doc; deserializeJson(doc, http.getString()); outTemp = doc["current"]["temperature_2m"]; outWind = doc["current"]["wind_speed_10m"]; outRain = doc["current"]["precipitation"]; }
    http.end(); lastWeatherUpdate = millis();
  }
}

void drawMenu() {
  display.clearDisplay();
  display.setFont(&Org_01);
  display.drawRect(0, 0, 128, 64, WHITE);
  showCenteredText("SELECT GAME", 1, 12);
  String g[] = {"RACING", "GALAXIAN", "BREAKOUT", "SNAKE"};
  for(int i=0; i<4; i++) {
    display.setCursor(35, 28+(i*9)); 
    if(menuIdx==i) display.print("> ");
    display.print(g[i]);
  }
  display.display();
}

void handleInput() {
  static bool lastA = false, lastB = false;
  static unsigned long comboStart = 0;
  bool a = (digitalRead(BTN_A) == LOW), b = (digitalRead(BTN_B) == LOW);
  
  if (a && b) {
    if (comboStart == 0) comboStart = millis();
    if (millis() - comboStart > 1500) { currentState = (currentState == WEATHER) ? GAME_SELECT : WEATHER; comboStart = 0; playTone(1000, 100); delay(500); }
  } else comboStart = 0;

  if (a && !lastA) {
    if (currentState == WEATHER) weatherPage = (weatherPage + 1) % 5;
    else if (currentState == GAME_SELECT) menuIdx = (menuIdx + 1) % 4;
    else if (currentState == SNAKE) snDir = (snDir + 3) % 4;
  }
  if (b && !lastB) {
    if (currentState == GAME_SELECT) { currentState = (State)(menuIdx + 2); resetGames(); }
    else if (currentState == SNAKE) snDir = (snDir + 1) % 4;
  }
  lastA = a; lastB = b;
}

void setup() {
  pinMode(BTN_A, INPUT_PULLUP); pinMode(BTN_B, INPUT_PULLUP); pinMode(BUZZER_PIN, OUTPUT);
  Wire.begin(SDA_PIN, SCL_PIN);
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) for(;;);
  bme.begin(0x76);
  prefs.begin("games", false);
  hiRacing = prefs.getInt("hiR", 0); hiGalaxian = prefs.getInt("hiG", 0);
  hiBreakout = prefs.getInt("hiB", 0); hiSnake = prefs.getInt("hiS", 0);
  
  WiFi.begin("NETGEAR32", "freshzoo126");
  configTime(-18000, 3600, "pool.ntp.org");
  for(int i=0; i<8; i++) { starX[i] = random(0, 128); starY[i] = random(0, 64); }
}

void loop() {
  handleInput();
  switch(currentState) {
    case WEATHER: drawWeather(); break;
    case GAME_SELECT: drawMenu(); break;
    case RACING: runRacing(); break;
    case GALAXIAN: runGalaxian(); break;
    case BREAKOUT: runBreakout(); break;
    case SNAKE: runSnake(); break;
  }
  delay(10);
}
